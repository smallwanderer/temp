// PortScanner.cpp
#include "stdafx.h"
#include "PortScanner.h"
#include <climits>

namespace
{
    // 레지스트리 문자열 값을 안전하게 읽기.
    // 레지스트리 문자열은 널 종료가 없을 수도 있어서 직접 끝을 붙입니다.
    BOOL ReadRegString(HKEY hKey, LPCTSTR pszValueName, CString& out)
    {
        out.Empty();

        DWORD dwType = 0;
        DWORD cbData = 0;
        if (::RegQueryValueEx(hKey, pszValueName, NULL, &dwType, NULL, &cbData) != ERROR_SUCCESS)
            return FALSE;
        if (dwType != REG_SZ && dwType != REG_EXPAND_SZ)
            return FALSE;
        if (cbData == 0)
            return TRUE;

        const int cchBuf = (int)(cbData / sizeof(TCHAR)) + 1;   // 널 문자용 여유 1칸
        LPTSTR pBuf = out.GetBuffer(cchBuf);
        DWORD cb = cbData;
        const LONG r = ::RegQueryValueEx(hKey, pszValueName, NULL, &dwType, (LPBYTE)pBuf, &cb);
        if (r != ERROR_SUCCESS)
        {
            out.ReleaseBuffer(0);
            return FALSE;
        }
        pBuf[cb / sizeof(TCHAR)] = _T('\0');
        out.ReleaseBuffer();
        return TRUE;
    }

    BOOL IsAllDigits(LPCTSTR psz)
    {
        if (psz == NULL || *psz == _T('\0'))
            return FALSE;
        for (; *psz; ++psz)
        {
            if (!_istdigit(*psz))
                return FALSE;
        }
        return TRUE;
    }

    // hKey 와 그 하위 키에서 값 이름 pszValueName 을 찾음 (기존 EnumerateKey 와 같은 역할).
    // "Properties" 는 일반 권한으로 열 수 없고 필요도 없어서 건너뜁니다.
    BOOL FindStringValueRecursive(HKEY hKey, LPCTSTR pszValueName, CString& out, int nDepth)
    {
        if (ReadRegString(hKey, pszValueName, out) && !out.IsEmpty())
            return TRUE;
        if (nDepth <= 0)
            return FALSE;

        for (DWORD i = 0; ; ++i)
        {
            TCHAR szSub[256];
            DWORD cchSub = _countof(szSub);
            const LONG r = ::RegEnumKeyEx(hKey, i, szSub, &cchSub, NULL, NULL, NULL, NULL);
            if (r == ERROR_NO_MORE_ITEMS)
                break;
            if (r != ERROR_SUCCESS)
                continue;
            if (_tcsicmp(szSub, _T("Properties")) == 0)
                continue;

            HKEY hSub = NULL;
            if (::RegOpenKeyEx(hKey, szSub, 0, KEY_READ, &hSub) != ERROR_SUCCESS)
                continue;
            const BOOL bFound = FindStringValueRecursive(hSub, pszValueName, out, nDepth - 1);
            ::RegCloseKey(hSub);
            if (bFound)
                return TRUE;
        }
        return FALSE;
    }

    // Services\<서비스>\Enum 의 "0", "1", ... 값 = 지금 이 드라이버가 붙은 장치의 인스턴스 경로.
    // ("Count", "NextInstance" 는 숫자 이름이 아니라서 자동으로 빠짐)
    int EnumDriverInstances(LPCTSTR pszServiceName, CStringArray& outPaths)
    {
        outPaths.RemoveAll();

        CString strKey;
        strKey.Format(_T("SYSTEM\\CurrentControlSet\\Services\\%s\\Enum"), pszServiceName);

        HKEY hKey = NULL;
        if (::RegOpenKeyEx(HKEY_LOCAL_MACHINE, strKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
            return 0;   // 드라이버가 없거나 연결된 장치가 없음

        for (DWORD i = 0; ; ++i)
        {
            TCHAR szName[64];
            DWORD cchName = _countof(szName);
            const LONG r = ::RegEnumValue(hKey, i, szName, &cchName, NULL, NULL, NULL, NULL);
            if (r == ERROR_NO_MORE_ITEMS)
                break;
            if (r != ERROR_SUCCESS || !IsAllDigits(szName))
                continue;

            CString strPath;
            if (ReadRegString(hKey, szName, strPath) && !strPath.IsEmpty())
                outPaths.Add(strPath);
        }
        ::RegCloseKey(hKey);
        return (int)outPaths.GetSize();
    }

    // Enum\<인스턴스 경로> 아래에서 PortName 읽기 (보통 "Device Parameters" 에 있음)
    BOOL ReadPortName(const CString& strInstancePath, CString& outPort)
    {
        outPort.Empty();

        HKEY hInst = NULL;
        const CString strKey = _T("SYSTEM\\CurrentControlSet\\Enum\\") + strInstancePath;
        if (::RegOpenKeyEx(HKEY_LOCAL_MACHINE, strKey, 0, KEY_READ, &hInst) != ERROR_SUCCESS)
            return FALSE;

        const BOOL bFound = FindStringValueRecursive(hInst, _T("PortName"), outPort, 2);
        ::RegCloseKey(hInst);
        return bFound;
    }

    BOOL ContainsNoCase(const CStringArray& arr, const CString& str)
    {
        for (INT_PTR i = 0; i < arr.GetSize(); ++i)
        {
            if (arr[i].CompareNoCase(str) == 0)
                return TRUE;
        }
        return FALSE;
    }

    // "COM12" -> 12. COM 형식이 아니면 맨 뒤로 가도록 INT_MAX
    int ComNumber(const CString& strPort)
    {
        if (strPort.GetLength() > 3 && strPort.Left(3).CompareNoCase(_T("COM")) == 0)
            return _ttoi(strPort.Mid(3));
        return INT_MAX;
    }

    // COM2 가 COM10 보다 앞에 오도록 숫자 기준 정렬 (개수가 적어서 삽입 정렬)
    void SortByComNumber(CPortScanList& list)
    {
        for (INT_PTR i = 1; i < list.GetSize(); ++i)
        {
            const PORT_SCAN_ENTRY key = list[i];
            const int nKey = ComNumber(key.strPort);
            INT_PTR j = i - 1;
            while (j >= 0 && ComNumber(list[j].strPort) > nKey)
            {
                list[j + 1] = list[j];
                --j;
            }
            list[j + 1] = key;
        }
    }
}

int CPortScanner::EnumSerialComm(CStringArray& out)
{
    out.RemoveAll();

    HKEY hKey = NULL;
    // KEY_ALL_ACCESS 는 관리자 권한이 필요하므로 읽기 전용으로 엶
    if (::RegOpenKeyEx(HKEY_LOCAL_MACHINE, _T("HARDWARE\\DEVICEMAP\\SERIALCOMM"),
                       0, KEY_READ, &hKey) != ERROR_SUCCESS)
    {
        return 0;   // COM 포트가 하나도 없으면 키 자체가 없을 수 있음
    }

    for (DWORD i = 0; ; ++i)
    {
        TCHAR szName[256];
        DWORD cchName = _countof(szName);
        const LONG r = ::RegEnumValue(hKey, i, szName, &cchName, NULL, NULL, NULL, NULL);
        if (r == ERROR_NO_MORE_ITEMS)
            break;
        if (r != ERROR_SUCCESS)
            continue;

        CString strPort;
        if (ReadRegString(hKey, szName, strPort) && !strPort.IsEmpty())
            out.Add(strPort);
    }

    ::RegCloseKey(hKey);   // 연 경우에만 닫음
    return (int)out.GetSize();
}

BOOL CPortScanner::Exists(LPCTSTR pszPort)
{
    if (pszPort == NULL || *pszPort == _T('\0'))
        return FALSE;

    CStringArray ports;
    EnumSerialComm(ports);
    return ContainsNoCase(ports, pszPort);
}

int CPortScanner::ScanTargetPorts(CPortScanList& out, LPCTSTR pszServiceName)
{
    out.RemoveAll();   // 매번 처음부터 다시 만듦 (중복으로 쌓이지 않게)

    CStringArray present;
    if (EnumSerialComm(present) == 0)
        return 0;

    CStringArray paths;
    EnumDriverInstances(pszServiceName, paths);

    for (INT_PTR i = 0; i < paths.GetSize(); ++i)
    {
        CString strPort;
        if (!ReadPortName(paths[i], strPort))
            continue;
        if (!ContainsNoCase(present, strPort))   // 지금 실제로 있는 포트만
            continue;
        if (FindPort(out, strPort) >= 0)         // 같은 포트가 두 번 나오면 한 번만
            continue;

        PORT_SCAN_ENTRY entry;
        entry.strPort = strPort;
        entry.strInstancePath = paths[i];
        out.Add(entry);
    }

    SortByComNumber(out);
    return (int)out.GetSize();
}

BOOL CPortScanner::IsSameList(const CPortScanList& a, const CPortScanList& b)
{
    if (a.GetSize() != b.GetSize())
        return FALSE;
    for (INT_PTR i = 0; i < a.GetSize(); ++i)
    {
        if (a[i].strPort.CompareNoCase(b[i].strPort) != 0)
            return FALSE;
        if (a[i].strInstancePath.CompareNoCase(b[i].strInstancePath) != 0)
            return FALSE;
    }
    return TRUE;
}

int CPortScanner::FindPort(const CPortScanList& list, LPCTSTR pszPort)
{
    for (INT_PTR i = 0; i < list.GetSize(); ++i)
    {
        if (list[i].strPort.CompareNoCase(pszPort) == 0)
            return (int)i;
    }
    return -1;
}
