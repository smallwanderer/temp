# 포트 자동 검색 v2 (원래 이름 유지, 콤보박스 없음)

v2에서는 **원래 Worker 코드의 함수 이름, 변수 이름, 검색 순서를 그대로 유지**했습니다. 고친 곳에는 `[수정]` 주석을 달아 두었으니, 원래 코드와 나란히 놓고 비교하면 됩니다.

| 폴더 | 방식 | 파일 |
|---|---|---|
| `A_common/` | 공용 클래스 `CPortSearch`를 Dlg와 Worker가 하나씩 가짐 | `PortSearch.h/.cpp`, `Dlg_usage.txt`, `Worker_usage.txt` |
| `B_separate/` | Dlg가 같은 이름의 함수를 자기 멤버로 따로 가짐 | `ISAT3_UPGRADERDlg_PortSearch.cpp`, `Dlg_usage.txt` |

`B_separate/ISAT3_UPGRADERDlg_PortSearch.cpp`는 `A_common/PortSearch.cpp`에서 클래스 이름(`CPortSearch::` → `CISAT3_UPGRADERDlg::`)만 바꾼 것입니다. 두 파일의 검색 코드 본문은 같습니다.

---

## 1. 원래 코드 ↔ v2 대응표

### 함수

| 원래 (CUpgradeWorker) | v2 A안 | v2 B안 (Dlg) | 비고 |
|---|---|---|---|
| `SearchPort(wchar_t *pcPort[])` | `CPortSearch::SearchPort()` | `CISAT3_UPGRADERDlg::SearchPort()` | 결과를 인자 대신 `m_strFoundPort`에 담음. A안의 Worker는 원래 시그니처 그대로 둔 채 안에서 호출 |
| `CheckPort(CString&)` | `CPortSearch::CheckPort(CString&)` | `CISAT3_UPGRADERDlg::CheckPort(CString&)` | 같음 |
| `PreSearchISAT30Data()` | `CPortSearch::PreSearchISAT30Data()` | 같은 이름 | 같음 |
| `SearchFTDI(unsigned int)` | `CPortSearch::SearchFTDI(unsigned int)` | 같은 이름 | 같음 |
| `EnumerateKey(HKEY, TCHAR*)` | `CPortSearch::EnumerateKey(...)` | 같은 이름 | 같음 |
| `EnumerateKey2(HKEY, TCHAR*)` | `CPortSearch::EnumerateKey2(...)` | 같은 이름 | 같음 |
| `FullSearchFTDI()` | 없음 | 없음 | 원래도 `return 0;` 뒤에 있어 실행되지 않던 코드 |
| `PreSearchFTDI()` | 없음 | 없음 | 원래도 호출하는 곳이 없음 |

### 변수

| 원래 (CUpgradeWorker) | v2 | 비고 |
|---|---|---|
| `PortInfo[MAX_PORT_NUM][PORT_NAME_LEN]` + `nPortCnt` | `m_strPortInfo` (CStringArray) | SERIALCOMM의 모든 COM 포트. 개수는 `GetCount()`. 배열 넘침이 없어짐 |
| `m_strFTDIPortPathInfo` | `m_strFTDIPortPathInfo` | 같음 (CArray<CString> → CStringArray) |
| `m_strFTDIPortInfo` | `m_strFTDIPortInfo` | 같음 |
| `m_port_info[i].strPort` | `m_strFoundPort[i]` | 최종 결과. `use_flag`, `BaudRate`, `info`는 Worker 전용이라 A안 Worker에서 채움 |
| `pcPort[]` | (A안 Worker) 그대로 | A안 Worker의 `SearchPort`가 `m_strPortInfo`로 채움 |
| `FTDIPortInfo[][]` | 없음 | 원래도 쓰이지 않음 |
| 지역 변수 `h_CommKey`, `Reg_Ret`, `Size`, `i_str`, `szBuffer`, `dwSize`, `pszName`, `dwNameLen`, `hKey`, `dwSubKeys`, `dwResult`, `Buf`, `BufLen`, `BufType`, `temp`, `temp1`, `gotIt` | 같은 이름 | 같음 |
| 지역 변수 `pOri`, `PortName`, `pDup`, `strPortLen`, `nPortCnt`(CheckPort), `Count`, `Buf`(PreSearch) | 삭제 | 쓰이지 않거나 버그 원인 |
| (없음) | `Query_Ret` | 새로 추가. 아래 수정 목록 참고 |

### Dlg에 새로 추가된 것 (원래 코드에 대응하는 것 없음)

| 이름 | 역할 |
|---|---|
| `OnDeviceChange` | COM 포트 추가/제거 시 타이머 시작 |
| `AutoSearchPort` | `SearchPort` 호출 후 `m_cCurStatus`에 결과 표시 |
| `IDT_PORT_SEARCH` | 500ms 대기 타이머 ID |
| `m_portSearch` (A안) | Dlg 전용 `CPortSearch` 객체 |

업그레이드 중인지는 원래 있던 `m_bUpgradeProgress`를 그대로 씁니다.

---

## 2. `[수정]` 목록 (원래 코드 대비 고친 곳)

| 함수 | 수정 | 원래 문제 |
|---|---|---|
| `SearchPort` | 시작할 때 목록 `RemoveAll()` | 검색할 때마다 중복으로 쌓임 |
| `SearchPort`, `CheckPort` | `RegCloseKey`를 `if` 안으로 | 열기 실패 시 열지 않은 키를 닫음 |
| `CheckPort` | `return TRUE` 앞에 `RegCloseKey` | 찾을 때마다 핸들 누수 |
| `CheckPort` | `_tcsncmp(..., strPortLen)` → `_tcsicmp` | COM1을 찾을 때 COM10~19가 있어도 TRUE |
| `CheckPort` | `GetBuffer(0)` 삭제 | `ReleaseBuffer` 짝이 없음 |
| `SearchPort`, `CheckPort` | `RegQueryValueEx` 결과를 `Query_Ret`로 분리 | 값 하나 읽기 실패가 `Reg_Ret`를 바꿔 for 루프가 중간에 끝남 → 나머지 포트를 못 봄 |
| `SearchPort`, `CheckPort` | `szBuffer` 0 초기화, `dwSize`에 널 문자 자리 남김 | 널 종료 보장 |
| `SearchPort` | 마지막 비교 `Compare` → `CompareNoCase` | 대소문자 차이로 못 찾는 경우 방지 |
| `PreSearchISAT30Data`, `SearchFTDI` | `dwSubKeys = 0` 초기화 | `RegQueryInfoKey` 실패 시 쓰레기 값만큼 루프 |
| `EnumerateKey`, `EnumerateKey2` | `RegQueryInfoKey` 실패 시 `RegCloseKey` 후 반환 | 핸들 누수 |
| `EnumerateKey`, `EnumerateKey2` | `memcpy` 후 널 종료, `REG_SZ`인지 확인 | 문자열 끝에 쓰레기가 붙을 수 있음 |
| `EnumerateKey` | 하위 키 루프에서 `dwNameLen`을 매번 루프 처음에 초기화, 실패 확인을 먼저 | `Properties`에서 `continue`하면 초기화를 건너뛰어 다음 하위 키 이름을 못 읽을 수 있음 |
| 전체 | `DEBUG_CSTR_STRs` → `TRACE` | 공용 클래스가 Worker 쪽 디버그 매크로에 의존하지 않게. A안 Worker는 원래 매크로로 결과를 출력함 |

`KEY_ALL_ACCESS`는 관리자로 실행 중이라 원래대로 두었습니다. 읽기만 하므로 `KEY_READ`로 바꿔도 됩니다.

---

## 3. 이전 버전(`port_scan/`) ↔ 원래 코드 대응표

이전 버전은 이름을 많이 바꿨습니다. 참고용으로 남겨 둡니다.

| 이전 버전 (`port_scan/`) | 원래 코드 |
|---|---|
| `CPortScanner::ScanTargetPorts` | `SearchPort` 전체 |
| `CPortScanner::EnumSerialComm` | `SearchPort` 앞부분 SERIALCOMM 루프 (`CheckPort`의 루프와도 같음) |
| `CPortScanner::Exists` | `CheckPort` |
| `EnumDriverInstances` | `PreSearchISAT30Data` + `EnumerateKey2` (`services\FTSER2K_AP_ISAT30\Enum`만 봄) |
| `ReadPortName` + `FindStringValueRecursive` | `SearchFTDI` + `EnumerateKey` |
| `ReadRegString` | `RegQueryValueEx` / `RegEnumValue` 후 `memcpy(temp, Buf, BufLen)` 하던 부분 |
| `ContainsNoCase`, `FindPort` | `SearchPort` 마지막 루프의 `temp.Compare(m_strFTDIPortInfo[j])` |
| `SortByComNumber`, `ComNumber`, `IsSameList` | 없음 (새 기능: COM 번호 정렬, 변경 여부 비교) |
| `PORT_SCAN_ENTRY.strPort` | `port_info_s.strPort` / `PortInfo[i]` |
| `PORT_SCAN_ENTRY.strInstancePath` | `m_strFTDIPortPathInfo[i]` |
| 지역 변수 `present` | `PortInfo[][]` + `nPortCnt` |
| 지역 변수 `paths` | `m_strFTDIPortPathInfo` |
| `out` / `found` (CPortScanList) | `m_port_info` |
| `hKey` / `r` | `h_CommKey`, `hKey` / `Reg_Ret`, `dwResult` |
| `szName` / `cchName` | `i_str` / `Size`, `pszName` / `dwNameLen` |
| `PORT_SCAN_DEFAULT_SERVICE` | `SZ_FTSER2K_AP_ISAT30`의 서비스 이름 부분 |
| Dlg: `RequestPortRescan`, `OnPortRescanTimer`, `RefreshPortList`, `UpdatePortCombo`, `GetSelectedPort`, `SetUpgradeBusy`, `m_bRescanPending`, `m_dwRescanFirstTick`, `m_portList`, `m_cPortCombo` | 없음 (새 기능). v2에서는 `OnDeviceChange` + `AutoSearchPort` 두 개로 줄임 |

---

## 확인이 필요한 점

- **빌드는 해 보지 않았습니다.** 이 환경에 MFC/Windows 빌드 도구가 없습니다. 유니코드 빌드를 가정했습니다.
- `.h`/`.cpp`는 UTF-8(BOM 포함)으로 저장했습니다.
- 타이머 ID `0x5100`이 다른 타이머 ID와 겹치지 않는지 확인하세요.
- v2에서는 이전 버전에 있던 "최대 2초까지만 미루기"를 빼서 단순하게 했습니다. 장치를 1~2초 간격으로 계속 꽂는 경우가 아니면 차이가 없습니다.
- 업그레이드가 끝난 뒤 재검색하면 상태 문구가 "연결된 장치 n개 : …"로 바뀝니다. 완료 메시지는 메시지박스로도 뜨기 때문에 그대로 두었습니다.
