// PortSearch.h
// 기존 CUpgradeWorker 의 포트 검색 코드를 그대로 옮긴 공용 클래스.
// 함수 이름, 변수 이름, 검색 순서는 기존 코드와 같고, 고친 곳에만 [수정] 표시가 있습니다.
//
// 사용법: Dlg 와 Worker 가 각자 자기 멤버로 하나씩 가집니다.
//         CPortSearch m_portSearch;
//   -> 객체가 따로라서 두 스레드가 같은 배열을 동시에 건드리는 일이 없습니다.
#pragma once

#include <afxtempl.h>

class CPortSearch
{
public:
    // 기존 CUpgradeWorker::SearchPort 와 같은 순서로 검색
    // 반환값 = 업그레이드 대상 포트 개수 (= m_strFoundPort 개수)
    int  SearchPort();

    // 기존 CUpgradeWorker::CheckPort 와 같음
    BOOL CheckPort(CString & strPort);

    // ---- 검색 결과 ----
    CStringArray m_strPortInfo;          // 기존 PortInfo[][] + nPortCnt : SERIALCOMM 의 모든 COM 포트
    CStringArray m_strFTDIPortPathInfo;  // 기존과 같음 : FTSER2K_AP_ISAT30 장치의 인스턴스 경로
    CStringArray m_strFTDIPortInfo;      // 기존과 같음 : 그 장치들의 PortName
    CStringArray m_strFoundPort;         // 기존 m_port_info[].strPort : 최종 결과 (위 두 목록에 모두 있는 포트)

private:
    void PreSearchISAT30Data();
    void SearchFTDI(unsigned int repeat_count);
    void EnumerateKey(HKEY hParentKey, TCHAR *pszKeyName);
    void EnumerateKey2(HKEY hParentKey, TCHAR *pszKeyName);
};
