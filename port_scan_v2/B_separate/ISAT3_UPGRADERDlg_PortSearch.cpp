// ISAT3_UPGRADERDlg_PortSearch.cpp
// [B안] Dlg 가 자기 검색 코드를 따로 가지는 방식.
// 기존 UpgradeWorker.cpp 의 SearchPort / CheckPort / PreSearchISAT30Data /
// SearchFTDI / EnumerateKey / EnumerateKey2 를 Dlg 멤버 함수로 그대로 복사했습니다.
// 함수/변수 이름은 Worker 와 같지만 Dlg 의 멤버이므로 Worker 의 것과 완전히 별개입니다.
// 고친 곳은 [수정] 으로 표시했습니다.
#include "stdafx.h"
#include "ISAT3_UPGRADER.h"
#include "ISAT3_UPGRADERDlg.h"

#define SZ_PORT_NAME            _T("PortName")
#define SZ_PROPERTIES           _T("Properties")
#define SZ_FTSER2K_AP_ISAT30    _T("SYSTEM\\CurrentControlSet\\services\\FTSER2K_AP_ISAT30")
#define SZ_COUNT_NAME           _T("Count")
#define SZ_NEXT_INSTANCE        _T("NextInstance")
#define SZ_ENUM                 _T("SYSTEM\\CurrentControlSet\\Enum\\")

int CISAT3_UPGRADERDlg::SearchPort()
{
    HKEY h_CommKey;
    LONG Reg_Ret;
    LONG Query_Ret;                 // [수정] 값 읽기 실패가 for 루프 조건(Reg_Ret)을 끊지 않도록 분리
    DWORD Size = MAX_PATH;
    wchar_t i_str[MAX_PATH];
    int i;

    // [수정] 검색할 때마다 목록 초기화 (안 하면 검색할 때마다 중복으로 쌓임)
    m_strPortInfo.RemoveAll();
    m_strFTDIPortPathInfo.RemoveAll();
    m_strFTDIPortInfo.RemoveAll();
    m_strFoundPort.RemoveAll();

    /*현재 연결된 컴포트 확인*/
    // (읽기만 하므로 KEY_READ 로 바꿔도 됨. 지금은 관리자 실행이라 기존대로 둠)
    Reg_Ret = RegOpenKeyEx(HKEY_LOCAL_MACHINE, _T("HARDWARE\\DEVICEMAP\\SERIALCOMM"), 0, KEY_ALL_ACCESS, &h_CommKey);

    if(Reg_Ret == ERROR_SUCCESS)
    {
        for(i=0; Reg_Ret==ERROR_SUCCESS; i++)
        {
            Reg_Ret = RegEnumValue(h_CommKey, i, i_str, &Size, NULL, NULL, NULL, NULL);
            if(Reg_Ret == ERROR_SUCCESS)
            {
                wchar_t szBuffer[MAX_PATH] = {0};                    // [수정] 0 으로 초기화
                DWORD dwType, dwSize = sizeof(szBuffer) - sizeof(wchar_t);   // [수정] 널 문자 자리 남김

                Query_Ret = RegQueryValueEx(h_CommKey, i_str, 0, &dwType, (LPBYTE)szBuffer, &dwSize);

                if (Query_Ret == ERROR_SUCCESS)
                {
                    m_strPortInfo.Add(szBuffer);    // 기존: wcscpy_s(PortInfo[nPortCnt++], PORT_NAME_LEN, szBuffer);
                    TRACE(_T("found %s port\n"), szBuffer);
                }
            }
            Size = MAX_PATH;
        }
        RegCloseKey(h_CommKey);     // [수정] 연 경우에만 닫기 (기존에는 if 밖에서 항상 닫았음)
    }

    PreSearchISAT30Data(); /* Data  */
    unsigned int nPreSearchCount = (unsigned int)m_strFTDIPortPathInfo.GetCount();
    TRACE(_T("found in Registry, FTDI %d port\n"), nPreSearchCount);

    if(nPreSearchCount > 0 && nPreSearchCount < 256)
        SearchFTDI(nPreSearchCount);
    else
        return 0;   // 기존과 같음. (기존의 return 0; 뒤 FullSearchFTDI(); 는 실행되지 않던 코드라 뺌)

    // 기존 마지막 루프: SERIALCOMM 포트(PortInfo) 중 FTDI 목록(m_strFTDIPortInfo)에 있는 것만 결과로
    for (i=0; i<(int)m_strPortInfo.GetCount(); i++)
    {
        CString temp(m_strPortInfo[i]);
        for(int j=0; j<(int)m_strFTDIPortInfo.GetCount(); j++)
        {
            if(temp.CompareNoCase(m_strFTDIPortInfo[j]) == 0)    // [수정] Compare -> CompareNoCase
            {
                m_strFoundPort.Add(temp);   // 기존: port_info_s test; ... m_port_info.Add(test);
                TRACE(_T("found match FTDI-current port %s port\n"), (LPCTSTR)temp);
                break;
            }
        }
    }

    int ret_value = (int)m_strFoundPort.GetCount();
    TRACE(_T("search complete %d port\n"), ret_value);
    return ret_value;
}

BOOL CISAT3_UPGRADERDlg::CheckPort(CString & strPort)
{
    // [수정] TCHAR * pOri = strPort.GetBuffer(0);  -> 삭제 (ReleaseBuffer 짝이 없었음. 아래에서 strPort 를 바로 씀)
    // [수정] 쓰이지 않던 PortName, pDup, strPortLen, nPortCnt 삭제
    HKEY h_CommKey;
    LONG Reg_Ret;
    LONG Query_Ret;                 // [수정] SearchPort 와 같은 이유로 분리
    DWORD Size = MAX_PATH;
    wchar_t i_str[MAX_PATH];
    int i;
    /*현재 연결된 컴포트 확인*/
    Reg_Ret = RegOpenKeyEx(HKEY_LOCAL_MACHINE, _T("HARDWARE\\DEVICEMAP\\SERIALCOMM"), 0, KEY_ALL_ACCESS, &h_CommKey);

    if(Reg_Ret == ERROR_SUCCESS)
    {
        for(i=0; Reg_Ret==ERROR_SUCCESS; i++)
        {
            Reg_Ret = RegEnumValue(h_CommKey, i, i_str, &Size, NULL, NULL, NULL, NULL);
            if(Reg_Ret == ERROR_SUCCESS)
            {
                wchar_t szBuffer[MAX_PATH] = {0};
                DWORD dwType, dwSize = sizeof(szBuffer) - sizeof(wchar_t);

                Query_Ret = RegQueryValueEx(h_CommKey, i_str, 0, &dwType, (LPBYTE)szBuffer, &dwSize);

                if (Query_Ret == ERROR_SUCCESS)
                {
                    // [수정] _tcsncmp(szBuffer, pOri, strPortLen) -> 이름 전체 비교
                    //        (기존에는 COM1 을 찾을 때 COM10~COM19 가 있어도 TRUE 였음)
                    if(_tcsicmp(szBuffer, strPort) == 0)
                    {
                        TRACE(_T("%s port 가 인식되었음 ^  ^\n"), szBuffer);
                        RegCloseKey(h_CommKey);     // [수정] 반환 전에 닫기
                        return TRUE;
                    }
                }
            }
            Size = MAX_PATH;
        }
        RegCloseKey(h_CommKey);     // [수정] 연 경우에만 닫기
    }

    TRACE(_T("%s port 가 없음 ㅠ  ㅠ\n"), (LPCTSTR)strPort);
    return FALSE;
}

void CISAT3_UPGRADERDlg::PreSearchISAT30Data()
{
    TCHAR pszName[MAX_PATH];
    DWORD dwNameLen = MAX_PATH;
    HKEY hStartKey = HKEY_LOCAL_MACHINE;
    HKEY hKey;
    DWORD dwSubKeys = 0;            // [수정] RegQueryInfoKey 실패 시 쓰레기 값으로 루프 돌지 않게 0 초기화
    DWORD dwResult;
    DWORD i;

    //
    // open FTSER2K
    //
    dwResult = RegOpenKeyEx(hStartKey, SZ_FTSER2K_AP_ISAT30, 0L, KEY_READ, &hKey);

    if (ERROR_SUCCESS == dwResult) {

        // 총 몇개의 서브키가 있는지 확인
        dwResult = RegQueryInfoKey(hKey, NULL, NULL, NULL, &dwSubKeys,
                                   NULL, NULL, NULL, NULL, NULL, NULL, NULL);

        //서브키 갯수만큼 돌자
        for (i = 0; i < dwSubKeys; i++) {

            //서브키중 i번째의 이름알아오기
            dwResult = RegEnumKeyEx(hKey, i, pszName, &dwNameLen, NULL, NULL, NULL, NULL);

            if (ERROR_SUCCESS == dwResult) {
                TRACE(_T("FTSER2K_AP_SS\\%s : \n"), pszName);
                EnumerateKey2(hKey, pszName);
            }

            pszName[0] = '\0';
            dwNameLen = MAX_PATH;
        }

        RegCloseKey(hKey);
    }
    else {
        TRACE(_T("Can't open %s (%d)\n"), SZ_FTSER2K_AP_ISAT30, dwResult);
    }
}

void CISAT3_UPGRADERDlg::SearchFTDI(unsigned int repeat_count)
{
    if (repeat_count != (unsigned int)m_strFTDIPortPathInfo.GetCount())
    {
        TRACE(_T("SearchFTDI fail !!!!!!![%d]\n"), __LINE__);
        return;
    }

    for(unsigned int j=0; j<repeat_count; j++)
    {
        TCHAR pszName[MAX_PATH];
        DWORD dwNameLen = MAX_PATH;
        HKEY hStartKey = HKEY_LOCAL_MACHINE;
        HKEY hKey;
        DWORD dwSubKeys = 0;        // [수정] 0 초기화
        DWORD dwResult;
        DWORD i;

        //
        // open FTDIBUS key
        //
        CString temp = SZ_ENUM + m_strFTDIPortPathInfo[j];

        dwResult = RegOpenKeyEx(hStartKey, temp, 0L, KEY_READ, &hKey);

        if (ERROR_SUCCESS == dwResult) {

            // 총 몇개의 서브키가 있는지 확인
            dwResult = RegQueryInfoKey(hKey, NULL, NULL, NULL, &dwSubKeys,
                                       NULL, NULL, NULL, NULL, NULL, NULL, NULL);

            //서브키 갯수만큼 돌자
            for (i = 0; i < dwSubKeys; i++) {

                //서브키중 i번째의 이름알아오기
                dwResult = RegEnumKeyEx(hKey, i, pszName, &dwNameLen, NULL, NULL, NULL, NULL);

                if (ERROR_SUCCESS == dwResult) {
                    TRACE(_T("FTDIBUS\\%s : "), pszName);
                    EnumerateKey(hKey, pszName);
                }

                pszName[0] = '\0';
                dwNameLen = MAX_PATH;
            }

            RegCloseKey(hKey);
        }
        else {
            TRACE(_T("Can't open HKEY_LOCAL_MACHINE\\%s (%d)\n"), (LPCTSTR)temp, dwResult);
        }
    }
}

void CISAT3_UPGRADERDlg::EnumerateKey(HKEY hParentKey, TCHAR *pszKeyName)
{
    TCHAR pszName[MAX_PATH];
    DWORD dwNameLen = MAX_PATH;
    DWORD dwResult;
    DWORD dwKeyCount;
    DWORD dwValueCount;
    DWORD i,gotIt;
    HKEY hKey;
    BYTE Buf[256];
    DWORD BufLen;
    DWORD BufType;

    dwResult = RegOpenKeyEx(hParentKey, pszKeyName, 0L, KEY_READ, &hKey);

    if (ERROR_SUCCESS != dwResult) {
        TRACE(_T("Can't open \\%s (%d)\n"), pszKeyName, dwResult);
        return;
    }

    //
    // get number of subkeys and values for this key
    //
    dwResult = RegQueryInfoKey(hKey, NULL, NULL, NULL, &dwKeyCount,
                               NULL, NULL, &dwValueCount, NULL, NULL, NULL, NULL);

    if (ERROR_SUCCESS != dwResult) {
        RegCloseKey(hKey);          // [수정] 닫지 않고 반환하던 것
        return;
    }

    //
    // enumerate values and search for PortName
    //
    for (i = 0, gotIt = 0; i < dwValueCount && gotIt == 0; i++) {

        BufLen = sizeof(Buf);
        dwResult = RegEnumValue(hKey, i, pszName, &dwNameLen, NULL, &BufType, Buf, &BufLen);

        if (ERROR_SUCCESS == dwResult) {

            if (_tcsicmp(pszName, SZ_PORT_NAME) == 0 && BufType == REG_SZ) {   // [수정] 문자열 값인지 확인
                TCHAR temp[512] = {0};                                         // [수정] 0 초기화
                memcpy(temp, Buf, BufLen);
                temp[BufLen / sizeof(TCHAR)] = _T('\0');                       // [수정] 널 종료 보장
                CString temp1(temp);
                m_strFTDIPortInfo.Add(temp1);
                TRACE(_T("@@ADD FTDI list - %s\n"), temp);
                gotIt = 1;
            }
        }

        pszName[0] = '\0';
        dwNameLen = MAX_PATH;
    }

    //
    // enumerate keys
    //
    for (i = 0; i < dwKeyCount && gotIt == 0; i++) {

        pszName[0] = '\0';          // [수정] 길이를 매번 루프 처음에 초기화
        dwNameLen = MAX_PATH;       //        (기존에는 Properties 에서 continue 하면 초기화를 건너뛰어
                                    //         다음 하위 키 이름을 못 읽을 수 있었음)

        dwResult = RegEnumKeyEx(hKey, i, pszName, &dwNameLen, NULL, NULL, NULL, NULL);
        if (ERROR_SUCCESS != dwResult)          // [수정] 실패 확인을 이름 비교보다 먼저
            continue;
        if (_tcsicmp(pszName, SZ_PROPERTIES) == 0)
            continue;

        EnumerateKey(hKey, pszName);
    }

    RegCloseKey(hKey);
}

void CISAT3_UPGRADERDlg::EnumerateKey2(HKEY hParentKey, TCHAR *pszKeyName)
{
    TCHAR pszName[MAX_PATH];
    DWORD dwNameLen = MAX_PATH;
    DWORD dwResult;
    DWORD dwKeyCount;
    DWORD dwValueCount;
    DWORD i,gotIt;
    HKEY hKey;
    BYTE Buf[256];
    DWORD BufLen;
    DWORD BufType;

    dwResult = RegOpenKeyEx(hParentKey, pszKeyName, 0L, KEY_READ, &hKey);

    if (ERROR_SUCCESS != dwResult) {
        TRACE(_T("Can't open \\%s (%d)\n"), pszKeyName, dwResult);
        return;
    }

    dwResult = RegQueryInfoKey(hKey, NULL, NULL, NULL, &dwKeyCount,
                               NULL, NULL, &dwValueCount, NULL, NULL, NULL, NULL);

    if (ERROR_SUCCESS != dwResult) {
        RegCloseKey(hKey);          // [수정] 닫지 않고 반환하던 것
        return;
    }

    //
    // enumerate values : Count, NextInstance 를 뺀 나머지 = 장치 인스턴스 경로
    //
    for (i = 0, gotIt = 0; i < dwValueCount && gotIt == 0; i++) {

        BufLen = sizeof(Buf);
        dwResult = RegEnumValue(hKey, i, pszName, &dwNameLen, NULL, &BufType, Buf, &BufLen);

        if (ERROR_SUCCESS == dwResult) {

            if (_tcsicmp(pszName, SZ_COUNT_NAME) == 0) {
                TRACE(_T(""));
            }
            else if(_tcsicmp(pszName, SZ_NEXT_INSTANCE) == 0) {
                TRACE(_T(""));
            }
            else if (BufType == REG_SZ)                             // [수정] 문자열 값만 (숫자 값이 경로로 들어가지 않게)
            {
                TCHAR temp[512] = {0};                              // [수정] 0 초기화
                memcpy(temp, Buf, BufLen);
                temp[BufLen / sizeof(TCHAR)] = _T('\0');            // [수정] 널 종료 보장
                CString temp1(temp);
                m_strFTDIPortPathInfo.Add(temp1);
                TRACE(_T("ADD FTDIPortPathInfo list - %s\n"), temp);
            }
        }
        if(ERROR_NO_MORE_ITEMS == dwResult)
            gotIt = 1;
        pszName[0] = '\0';
        dwNameLen = MAX_PATH;
    }
    RegCloseKey(hKey);
}
