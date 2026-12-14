# Dlg 포트 자동 검색 (시작 시 + 장치 변경 시)

두 가지 방식으로 구현했습니다. **Dlg 쪽 동작은 두 방식이 완전히 같고**, 검색 코드가 어디에 있느냐만 다릅니다.

| | A안: `CPortScanner` 공용 | B안: Dlg 와 Worker 가 따로 |
|---|---|---|
| 폴더 | `A_common_scanner/` | `B_separate/` |
| 새 파일 | `PortScanner.h/.cpp`, `ISAT3_UPGRADERDlg_PortScan.cpp` | `ISAT3_UPGRADERDlg_PortScan.cpp` |
| Worker 수정 | `CheckPort`, `SearchPort`를 공용 클래스로 교체 | 필수 아님 (`CheckPort` 버그 한 줄 수정 권장) |
| 검색 코드 | 한 곳 | 두 곳 (Dlg용 / Worker용) |
| 버그 수정 | 한 번에 양쪽 적용 | 양쪽을 각각 고쳐야 함 |
| 기존 동작 영향 | Worker 검색 결과 형식이 조금 달라짐 (`Worker_changes.txt` 참고) | Worker 는 그대로 |
| 추천 | 장기적으로, 멀티 업그레이드까지 고려하면 | 지금 Worker 를 건드리기 부담스러우면 |

## 적용 방법

각 폴더의 `Dlg_changes.txt`에 순서대로 적어 두었습니다.

1. 새 `.cpp`/`.h` 파일을 프로젝트에 추가
2. 리소스에 콤보박스 `IDC_COMBO_PORT` 추가 (Drop List, Sort 끔)
3. `ISAT3_UPGRADERDlg.h`에 선언 추가
4. `ISAT3_UPGRADERDlg.cpp`에 8곳 정도 한두 줄씩 추가
5. (A안) `A_common_scanner/Worker_changes.txt`대로 Worker 교체

Dlg 멤버 함수를 별도 파일(`ISAT3_UPGRADERDlg_PortScan.cpp`)로 분리해서, 기존 Dlg .cpp는 크게 고치지 않아도 됩니다.

## 동작

```
프로그램 시작 ─▶ RefreshPortList(true)
                      │
COM 포트 추가/제거 ─▶ OnDeviceChange ─▶ RequestPortRescan ─▶ 500ms 타이머 (연속이면 재시작, 최대 2초)
                                                                  │
                                                     OnPortRescanTimer ─▶ RefreshPortList
                                                                              │
                                       레지스트리 전체 다시 읽기 ─▶ 바뀐 게 있으면 콤보박스 갱신
                                                                    (선택 유지, 1개면 자동 선택)

업그레이드 시작 ─▶ SetUpgradeBusy(true)  : 재검색 중단, 콤보박스 비활성
업그레이드 끝   ─▶ SetUpgradeBusy(false) : 콤보박스 활성, 재검색 1회
```

- 모든 처리는 메인 스레드에서만 일어나고, Dlg 목록(`m_portList`)과 Worker 목록(`m_port_info`)은 따로입니다.
- 업그레이드 중의 장치 변경은 Worker의 `OnDeviceChange`(재부팅 추적)만 처리합니다.

## 확인이 필요한 점

- **빌드는 해 보지 않았습니다.** 이 환경에 MFC/Windows 빌드 도구가 없습니다. 유니코드 빌드를 가정했습니다.
- `.h`/`.cpp` 파일은 UTF-8 (BOM 포함)으로 저장되어 있어 VS에서 한글 주석이 깨지지 않습니다. 기존 파일이 CP949라면 같은 인코딩으로 맞춰도 됩니다.
- 타이머 ID `0x5100`이 `project_define.h`의 다른 타이머 ID와 겹치지 않는지 확인하세요.
- `OnWndThreadBtnCtrl`의 주석과 실제 코드가 반대입니다. 코드 기준(`wParam == 1` = 끝남)으로 작성했습니다.
- 대상 장치는 `Services\FTSER2K_AP_ISAT30\Enum`(지금 연결된 장치 목록)에서 찾습니다. 기존 Worker 코드는 그 서비스 키 아래 모든 하위 키를 훑었는데, 정상 환경에서는 결과가 같습니다.
- 선택한 포트를 Worker 에 넘기는 부분(Start 연동)은 Worker 의 시작 흐름에 따라 달라서 확인 코드 예시만 넣었습니다 (`Dlg_changes.txt` 4번).
