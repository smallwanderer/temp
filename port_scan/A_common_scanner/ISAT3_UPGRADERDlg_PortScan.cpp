// ISAT3_UPGRADERDlg_PortScan.cpp
// [A안] CPortScanner 공용 클래스를 쓰는 Dlg 쪽 포트 자동 검색.
//
// 기존 ISAT3_UPGRADERDlg.cpp 를 길게 고치지 않도록 새 파일로 분리했습니다.
// 같은 클래스의 멤버 함수이므로 프로젝트에 이 파일만 추가하면 됩니다.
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
#include "PortScanner.h"
#include <dbt.h>

// WM_DEVICECHANGE: Windows 가 모든 최상위 창에 SendMessage 로 보냄.
// 여기서 오래 걸리는 일을 하면 시스템 알림 전체가 늦어지므로 타이머만 걸고 바로 반환합니다.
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
    // DBT_DEVNODES_CHANGED 는 포트와 무관한 변화에도 자주 오므로 Dlg 에서는 무시
    return TRUE;
}

// 재검색 예약 (디바운스)
// 연속으로 이벤트가 오면 타이머를 다시 시작해서 마지막 이벤트 후 한 번만 검색합니다.
// 단, 첫 이벤트로부터 PORT_RESCAN_MAX_WAIT_MS 가 지나면 더 미루지 않습니다.
void CISAT3_UPGRADERDlg::RequestPortRescan()
{
    if (m_bUpgradeProgress)
        return;   // 업그레이드 중: 끝나면 SetUpgradeBusy(false) 에서 다시 요청됨

    const DWORD dwNow = ::GetTickCount();
    if (!m_bRescanPending)
    {
        m_bRescanPending = true;
        m_dwRescanFirstTick = dwNow;
    }
    else if (dwNow - m_dwRescanFirstTick >= (DWORD)PORT_RESCAN_MAX_WAIT_MS)
    {
        return;   // 이미 오래 기다렸음: 지금 걸려 있는 타이머가 곧 만료되도록 둠
    }

    // 같은 ID 로 SetTimer 하면 기존 타이머가 교체(= 처음부터 다시 시작)됨
    SetTimer(IDT_PORT_RESCAN, PORT_RESCAN_DELAY_MS, NULL);
}

// OnTimer 의 case IDT_PORT_RESCAN 에서 호출
void CISAT3_UPGRADERDlg::OnPortRescanTimer()
{
    KillTimer(IDT_PORT_RESCAN);
    m_bRescanPending = false;

    if (m_bUpgradeProgress)
        return;

    RefreshPortList();
}

// 레지스트리에서 현재 상태 전체를 다시 읽어 목록을 갱신.
// 변경분이 아니라 전체를 읽으므로 이벤트가 몇 번 오든 결과는 같습니다.
void CISAT3_UPGRADERDlg::RefreshPortList(bool bForceUpdateUI)
{
    CString strKeep;
    GetSelectedPort(strKeep);   // 사용자가 고른 포트 기억

    CPortScanList found;        // Dlg 자신의 지역 변수에 결과를 받음
    CPortScanner::ScanTargetPorts(found);

    if (!bForceUpdateUI && CPortScanner::IsSameList(found, m_portList))
        return;                 // 변화 없음: 콤보박스를 건드리지 않음 (열려 있는 목록이 닫히지 않게)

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
        // InsertString(-1) 은 CBS_SORT 가 있어도 정렬하지 않음 (COM2 < COM10 순서 유지)
        const int nIdx = m_cPortCombo.InsertString(-1, m_portList[i].strPort);
        if (!strKeepSelection.IsEmpty() &&
            m_portList[i].strPort.CompareNoCase(strKeepSelection) == 0)
        {
            nSel = nIdx;
        }
    }

    // 기존 선택이 사라졌고 장치가 1개뿐이면 자동 선택
    if (nSel < 0 && m_portList.GetSize() == 1)
        nSel = 0;

    m_cPortCombo.SetCurSel(nSel);

    // 상태 표시 (문자열은 필요하면 String Table 로 옮기세요)
    if (m_portList.GetSize() == 0)
        m_cCurStatus.SetWindowText(_T("장치를 연결해 주세요."));
    else if (nSel < 0)
        m_cCurStatus.SetWindowText(_T("업그레이드할 포트를 선택해 주세요."));
    // 선택이 정상이면 기존 상태 문구(완료 메시지 등)를 지우지 않음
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

// 업그레이드 시작/종료 시 호출. m_bUpgradeProgress 는 이 함수로만 바꾸세요.
void CISAT3_UPGRADERDlg::SetUpgradeBusy(bool bBusy)
{
    m_bUpgradeProgress = bBusy;

    if (m_cPortCombo.GetSafeHwnd() != NULL)
        m_cPortCombo.EnableWindow(bBusy ? FALSE : TRUE);

    if (bBusy)
    {
        KillTimer(IDT_PORT_RESCAN);   // 대기 중이던 재검색 취소
        m_bRescanPending = false;
    }
    else
    {
        RequestPortRescan();          // 업그레이드 중에 놓친 연결/제거 반영
    }
}
