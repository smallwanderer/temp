// ISAT3_UPGRADERDlg_PortScan.cpp
// [B안] Dlg 가 자기 검색 코드를 따로 가지는 방식.
//
// Worker 코드는 건드리지 않습니다. 검색 로직은 이 파일 안에서만 쓰는 함수(익명 namespace)로 두어
// Worker 의 SearchPort / m_port_info 등과 완전히 분리됩니다.
// (헤더 선언과 기존 코드에 넣을 몇 줄은 Dlg_changes.txt 참고)
//
// 동작 요약
//   - 프로그램 시작 시 1회 검색 (OnInitDialog -> RefreshPortList(true))
//   - COM 포트 추가/제거 시 500ms 디바운스 후 검색 (최대 2초까지만 미룸)
//   - 업그레이드 중에는 검색하지 않음 (재부팅 추적은 Worker 담당)
//   - 업그레이드가 끝나면 한 번 다시 검색
//   - 모든 처리는 메인 스레드에서만 일어나며, Worker 의 변수는 건드리지 않음
#include "stdafx.h"
#include "ISAT3_UPGRADER.h"
#include "ISAT3_UPGRADERDlg.h"
#include <dbt.h>
#include <climits>

// ============================================================================
// Dlg 전용 검색 코드 (Worker 의 SearchPort 와 같은 일을 하지만 별도 구현)
// ============================================================================
namespace
{
    const TCHAR* const TARGET_SERVICE = _T("FTSER2K_AP_ISAT30");

    // 레지스트리 문자열 값을 안전하게 읽기 (널 종료가 없을 수도 있어서 직접 붙임)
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

        const int cchBuf = (int)(cbData / sizeof(TCHAR)) + 1;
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

    BOOL ContainsNoCase(const CStringArray& arr, const CString& str)
    {
        for (INT_PTR i = 0; i < arr.GetSize(); ++i)
        {
            if (arr[i].CompareNoCase(str) == 0)
                return TRUE;
        }
        return FALSE;
    }

    // 지금 존재하는 COM 포트 전부 (HARDWARE\DEVICEMAP\SERIALCOMM)
    void EnumSerialComm(CStringArray& out)
    {
        out.RemoveAll();

        HKEY hKey = NULL;
        if (::RegOpenKeyEx(HKEY_LOCAL_MACHINE, _T("HARDWARE\\DEVICEMAP\\SERIALCOMM"),
                           0, KEY_READ, &hKey) != ERROR_SUCCESS)
        {
            return;   // 포트가 하나도 없으면 키가 없을 수 있음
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
        ::RegCloseKey(hKey);
    }

    // Services\<서비스>\Enum 의 "0","1",... = 이 드라이버가 붙은 장치의 인스턴스 경로
    void EnumDriverInstances(CStringArray& outPaths)
    {
        outPaths.RemoveAll();

        CString strKey;
        strKey.Format(_T("SYSTEM\\CurrentControlSet\\Services\\%s\\Enum"), TARGET_SERVICE);

        HKEY hKey = NULL;
        if (::RegOpenKeyEx(HKEY_LOCAL_MACHINE, strKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
            return;

        for (DWORD i = 0; ; ++i)
        {
            TCHAR szName[64];
            DWORD cchName = _countof(szName);
            const LONG r = ::RegEnumValue(hKey, i, szName, &cchName, NULL, NULL, NULL, NULL);
            if (r == ERROR_NO_MORE_ITEMS)
                break;
            if (r != ERROR_SUCCESS || !IsAllDigits(szName))   // Count, NextInstance 제외
                continue;

            CString strPath;
            if (ReadRegString(hKey, szName, strPath) && !strPath.IsEmpty())
                outPaths.Add(strPath);
        }
        ::RegCloseKey(hKey);
    }

    // hKey 와 하위 키에서 값 찾기 ("Properties" 는 권한이 없어 건너뜀)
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
            if (r != ERROR_SUCCESS || _tcsicmp(szSub, _T("Properties")) == 0)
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

    // Enum\<인스턴스 경로> 아래의 PortName (보통 "Device Parameters" 에 있음)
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

    int ComNumber(const CString& strPort)
    {
        if (strPort.GetLength() > 3 && strPort.Left(3).CompareNoCase(_T("COM")) == 0)
            return _ttoi(strPort.Mid(3));
        return INT_MAX;
    }

    void SortByComNumber(CStringArray& arr)
    {
        for (INT_PTR i = 1; i < arr.GetSize(); ++i)
        {
            const CString key = arr[i];
            const int nKey = ComNumber(key);
            INT_PTR j = i - 1;
            while (j >= 0 && ComNumber(arr[j]) > nKey)
            {
                arr[j + 1] = arr[j];
                --j;
            }
            arr[j + 1] = key;
        }
    }

    // 업그레이드 대상 포트 = 대상 드라이버 장치의 PortName ∩ 지금 존재하는 COM 포트
    void ScanTargetPorts(CStringArray& out)
    {
        out.RemoveAll();   // 매번 처음부터

        CStringArray present;
        EnumSerialComm(present);
        if (present.IsEmpty())
            return;

        CStringArray paths;
        EnumDriverInstances(paths);

        for (INT_PTR i = 0; i < paths.GetSize(); ++i)
        {
            CString strPort;
            if (!ReadPortName(paths[i], strPort))
                continue;
            if (!ContainsNoCase(present, strPort))
                continue;
            if (ContainsNoCase(out, strPort))
                continue;
            out.Add(strPort);
        }
        SortByComNumber(out);
    }

    BOOL IsSameList(const CStringArray& a, const CStringArray& b)
    {
        if (a.GetSize() != b.GetSize())
            return FALSE;
        for (INT_PTR i = 0; i < a.GetSize(); ++i)
        {
            if (a[i].CompareNoCase(b[i]) != 0)
                return FALSE;
        }
        return TRUE;
    }
}

// ============================================================================
// Dlg 멤버 함수 (A안과 같은 흐름)
// ============================================================================

// WM_DEVICECHANGE: 타이머만 걸고 바로 반환
BOOL CISAT3_UPGRADERDlg::OnDeviceChange(UINT nEventType, DWORD_PTR dwData)
{
    if (nEventType == DBT_DEVICEARRIVAL || nEventType == DBT_DEVICEREMOVECOMPLETE)
    {
        PDEV_BROADCAST_HDR pHdr = reinterpret_cast<PDEV_BROADCAST_HDR>(dwData);
        if (pHdr != NULL && pHdr->dbch_devicetype == DBT_DEVTYP_PORT)
        {
            RequestPortRescan();
        }
    }
    return TRUE;
}

void CISAT3_UPGRADERDlg::RequestPortRescan()
{
    if (m_bUpgradeProgress)
        return;

    const DWORD dwNow = ::GetTickCount();
    if (!m_bRescanPending)
    {
        m_bRescanPending = true;
        m_dwRescanFirstTick = dwNow;
    }
    else if (dwNow - m_dwRescanFirstTick >= (DWORD)PORT_RESCAN_MAX_WAIT_MS)
    {
        return;
    }

    SetTimer(IDT_PORT_RESCAN, PORT_RESCAN_DELAY_MS, NULL);
}

void CISAT3_UPGRADERDlg::OnPortRescanTimer()
{
    KillTimer(IDT_PORT_RESCAN);
    m_bRescanPending = false;

    if (m_bUpgradeProgress)
        return;

    RefreshPortList();
}

void CISAT3_UPGRADERDlg::RefreshPortList(bool bForceUpdateUI)
{
    CString strKeep;
    GetSelectedPort(strKeep);

    CStringArray found;
    ScanTargetPorts(found);   // 이 파일의 함수 (Worker 코드 아님)

    if (!bForceUpdateUI && IsSameList(found, m_portList))
        return;

    m_portList.Copy(found);
    UpdatePortCombo(strKeep);
}

void CISAT3_UPGRADERDlg::UpdatePortCombo(const CString& strKeepSelection)
{
    if (m_cPortCombo.GetSafeHwnd() == NULL)
        return;

    m_cPortCombo.ResetContent();

    int nSel = -1;
    for (INT_PTR i = 0; i < m_portList.GetSize(); ++i)
    {
        const int nIdx = m_cPortCombo.InsertString(-1, m_portList[i]);
        if (!strKeepSelection.IsEmpty() &&
            m_portList[i].CompareNoCase(strKeepSelection) == 0)
        {
            nSel = nIdx;
        }
    }

    if (nSel < 0 && m_portList.GetSize() == 1)
        nSel = 0;

    m_cPortCombo.SetCurSel(nSel);

    if (m_portList.GetSize() == 0)
        m_cCurStatus.SetWindowText(_T("장치를 연결해 주세요."));
    else if (nSel < 0)
        m_cCurStatus.SetWindowText(_T("업그레이드할 포트를 선택해 주세요."));
}

BOOL CISAT3_UPGRADERDlg::GetSelectedPort(CString& strPort) const
{
    strPort.Empty();
    if (m_cPortCombo.GetSafeHwnd() == NULL)
        return FALSE;

    const int nSel = m_cPortCombo.GetCurSel();
    if (nSel == CB_ERR)
        return FALSE;

    m_cPortCombo.GetLBText(nSel, strPort);
    return !strPort.IsEmpty();
}

// Start 직전 확인용: 포트가 지금도 존재하는가 (이름 전체 비교)
BOOL CISAT3_UPGRADERDlg::IsPortPresent(const CString& strPort) const
{
    CStringArray present;
    EnumSerialComm(present);
    return ContainsNoCase(present, strPort);
}

void CISAT3_UPGRADERDlg::SetUpgradeBusy(bool bBusy)
{
    m_bUpgradeProgress = bBusy;

    if (m_cPortCombo.GetSafeHwnd() != NULL)
        m_cPortCombo.EnableWindow(bBusy ? FALSE : TRUE);

    if (bBusy)
    {
        KillTimer(IDT_PORT_RESCAN);
        m_bRescanPending = false;
    }
    else
    {
        RequestPortRescan();
    }
}
