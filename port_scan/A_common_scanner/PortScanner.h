// PortScanner.h
// Dlg와 Worker가 같이 쓰는 포트 검색 클래스.
//
// - 멤버 변수(상태)가 없고 레지스트리를 읽기만 하므로 어느 스레드에서 불러도 안전합니다.
// - 결과는 항상 호출한 쪽이 넘겨준 변수에 담기므로, Dlg와 Worker가 같은 배열을 공유하지 않습니다.
#pragma once

#include <afxtempl.h>

// 업그레이드 대상 장치의 드라이버 서비스 이름
#define PORT_SCAN_DEFAULT_SERVICE   _T("FTSER2K_AP_ISAT30")

// 검색된 포트 하나
struct PORT_SCAN_ENTRY
{
    CString strPort;          // 예: "COM5"
    CString strInstancePath;  // 예: "FTDIBUS\VID_0403+PID_xxxx+A1B2C3D4A\0000"
                              //     (가운데 부분에 FTDI 시리얼 번호가 들어 있음)
};

typedef CArray<PORT_SCAN_ENTRY, const PORT_SCAN_ENTRY&> CPortScanList;

class CPortScanner
{
public:
    // HARDWARE\DEVICEMAP\SERIALCOMM 에 있는 (= 지금 존재하는) COM 포트 전부
    static int  EnumSerialComm(CStringArray& out);

    // 포트가 지금 존재하는가? 이름 전체를 대소문자 무시로 비교 (COM1 과 COM10 을 구분)
    static BOOL Exists(LPCTSTR pszPort);

    // 업그레이드 대상 포트 검색
    //   = 대상 드라이버(서비스)가 붙은 장치의 PortName  ∩  지금 존재하는 COM 포트
    // out 은 매번 비우고 새로 채움. COM 번호 순으로 정렬됨.
    static int  ScanTargetPorts(CPortScanList& out,
                                LPCTSTR pszServiceName = PORT_SCAN_DEFAULT_SERVICE);

    // 두 목록이 같은가 (포트 이름, 인스턴스 경로, 순서까지)
    static BOOL IsSameList(const CPortScanList& a, const CPortScanList& b);

    // 목록에서 포트 위치 찾기. 없으면 -1
    static int  FindPort(const CPortScanList& list, LPCTSTR pszPort);
};
