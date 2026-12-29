[![Linux and Mac Build Status](https://travis-ci.org/nickbnf/glogg.svg?branch=master)](https://travis-ci.org/nickbnf/glogg)
 [![Windows Build Status](https://ci.appveyor.com/api/projects/status/github/nickbnf/glogg?svg=true)](https://ci.appveyor.com/project/nickbnf/glogg)

glogg - the fast, smart log explorer
=====================================

glogg is a multi-platform GUI application that helps browse and search
through long and complex log files.  It is designed with programmers and
system administrators in mind and can be seen as a graphical, interactive
combination of grep and less.

## Main features

* Runs on Unix-like systems, Windows and Mac thanks to Qt
* Provides a second window showing the result of the current search
* Reads UTF-8 and ISO-8859-1 files
* Supports grep/egrep like regular expressions
* Colorizes the log and search results
* Displays a context view of where in the log the lines of interest are
* Is fast and reads the file directly from disk, without loading it into memory
* Is open source, released under the GPL

## 기능 상세 (custom_glogg)

custom_glogg는 glogg를 기반으로 하며, 다음 기능을 제공합니다.

| 분류 | 내용 |
|---|---|
| 파일 열기 | 탭으로 여러 파일 열기, 드래그 앤 드롭, 최근 파일, 이전 세션 복원 |
| 대용량 처리 | 줄 위치만 압축 인덱싱하고 본문은 디스크에서 직접 읽음, 진행률 표시와 중단 |
| 검색 (하단 창) | 정규식 또는 고정 문자열, 대소문자 무시, 자동 갱신, 검색 기록 50개 |
| QuickFind | 현재 창 안에서 찾기, 입력 중 검색, 선택한 단어로 찾기 |
| 마크 | 관심 있는 줄을 표시하고 하단 창에 매치와 함께 모아 보기 |
| 하단 창 표시 | 마크와 매치 / 마크만 / 매치만 |
| AI 패널 | 검색 창 아래에서 Claude Code 또는 ChatGPT Codex에 질문. 할 일(`Task`)과 사용할 로그 범위(`Input`)를 따로 선택 |
| USB 시나리오 분석 | 안드로이드 로그에서 USB 시나리오를 찾아 시퀀스 다이어그램과 로그 단계 리포트 생성 |
| 시퀀스 역추적 | 시나리오를 몰라도 USB 로그에서 동작 구간을 찾아 같은 결과를 만들고 예상 시나리오를 제시 |
| 추천 키워드 생성 | 이벤트가 일어난 순간을 찾는 데 쓸 키워드를 AI가 만들어 `Keywords` 창에 추가 |
| 반복 구간 찾기 | USB, Vibrator, Battery 등 고른 관점의 로그에서 반복되는 구간의 횟수와 간격을 계산하고, 여러 모듈에 걸친 반복은 묶어서 추천 (AI 없이 사용 가능) |
| 반복 구간을 검색 결과에 추가 | 구간 전체나 일부 회차를 골라 검색 결과에 추가하고, 구간별 색과 몇 번째 반복인지 표시 |
| 키워드 창 | 정규식 키워드를 파일로 관리하고, 체크한 키워드(최대 20개)를 한 번에 검색, 결과를 키워드별 색으로 구분 |
| 커널 로그 시각, 시간순 정렬 | 검색 결과의 커널 로그 줄에 실제 시각을 표시하고, logcat과 커널 로그를 시간순으로 섞어 정렬 |
| 줄 사이 시간 차이 | 검색 결과에서 선택한 줄들의 시간 차이를 팝업 창으로 표시 (`Diff time`) |
| 검색 결과에서 줄 빼기 | 선택한 줄을 확인 후 검색 결과에서만 제거 (`Remove from search results`) |
| 색상 필터 | 정규식별 글자색·배경색 지정 (먼저 맞는 필터를 적용) |
| 실시간 추적 | 파일 변경 자동 감지, `tail -f` 방식 추적, 잘린(truncate) 파일 감지 |
| 오버뷰 | 오른쪽 막대에 매치와 마크 위치 표시, 클릭해서 이동 |
| 인코딩 | 자동 감지(ASCII, UTF-8, BOM이 있는 UTF-16), 수동 선택: ISO-8859-1, UTF-8, UTF-16LE/BE, CP1251, CP1252, Big5, GB18030, Shift_JIS, KOI8-R, CP949/EUC-KR |
| 단일 인스턴스 | 이미 실행 중이면 그 창에서 파일을 엶 |

CP949/EUC-KR 파일은 자동으로 감지되지 않으므로 `Encoding` 메뉴에서 직접 선택해야 합니다.

### 키워드 창

메인 창 오른쪽의 `Keywords` 창에서 자주 쓰는 검색어를 파일로 관리합니다. `View > Keywords`에서 숨길 수 있습니다.

키워드 파일은 한 줄에 하나씩 `comment<>키워드` 또는 `comment<>키워드<>색` 형식이며, 키워드에는 정규식을 쓸 수 있습니다.
색은 `#rrggbb`(16진수 6자리)로 적고, 생략하면 기본 색을 사용합니다.

    USB 상태<>USB_STATE=\w+
    오류<>fail|error<>#ff8080

1. `Load...`로 키워드 파일을 엽니다. 마지막에 사용한 파일은 다음에 시작할 때 자동으로 열립니다.
2. 검색할 키워드를 체크합니다(최대 20개). 많이 체크할수록 검색이 느려질 수 있습니다.
3. `Search`를 누르면 체크한 키워드 중 하나라도 맞는 줄이 현재 탭의 검색 결과 창에 나옵니다. 검색 입력칸의 내용은 이 검색으로 바뀝니다.
4. 키워드를 체크하면 목록의 체크박스 옆에 색이 표시되고, 검색 결과에서 그 키워드에 맞은 글자가 같은 색으로 표시됩니다.
   줄 앞의 원도 그 줄에 맞은 키워드의 색이며, 여러 개가 맞으면 목록에서 가장 위에 있는 키워드의 색입니다.
   색을 바꾸려면 키워드를 선택하고 `Color...`를 누릅니다(우클릭 메뉴도 가능). 검색 결과에 바로 반영되고, `Save`를 누르면 키워드 파일에 함께 저장됩니다.
   우클릭 메뉴의 `Default color`는 기본 색으로 되돌립니다.
   체크를 바꾼 뒤에는 다시 `Search`를 눌러야 결과의 색이 바뀝니다.

* AI가 이벤트에 맞는 키워드를 만들어 목록에 추가하게 할 수도 있습니다([추천 키워드 생성](#추천-키워드-생성)).
* 아래 입력칸과 `Add`로 추가하고, 목록을 더블클릭해 수정하고, `Delete`로 삭제합니다.
* `Save`는 로딩한 파일에 저장할지 묻고 저장합니다. 파일 이름 옆의 `*`는 저장하지 않은 변경이 있다는 뜻입니다.
* 첫 번째 `<>` 뒤의 모든 글자가 키워드이며(끝에 붙은 `<>#rrggbb`는 제외), 앞뒤 공백도 포함됩니다.
* `<>`가 없는 줄은 목록에 보이지 않지만 저장해도 파일에 남습니다.
* 정규식이 잘못된 키워드는 빨간색으로 표시되며 체크할 수 없습니다.
* 파일은 UTF-8과 CP949를 지원하고, 저장할 때 원래 인코딩을 유지합니다.

### 커널 로그 시각과 시간순 정렬

커널 로그에는 부팅 후 초(`[176487.603937]`)만 있어서 logcat과 비교하기 어렵습니다. 검색 결과에 커널 로그 줄이 있으면
줄 번호 옆에 날짜와 시각이 표시됩니다. 커널 시각에서 환산한 값에는 `≈`가 붙습니다.

* 커널 로그의 `!@Sync: ... [2026-12-26 00:14:52.142]` 줄을 가장 먼저 기준으로 사용합니다. `!@Sync`에서 이어지지 않는 구간은 suspend 시각(UTC), dumpState의 `sec_pm_log`와 `tsp_msg`에 적힌 UTC 시각, USB 이벤트 등을 사용합니다.
* 커널 로그가 끊기지 않고 이어지면(줄 사이 30초 이내) 기준점에서 멀어도 환산합니다. 중간에 suspend가 있으면 `Timekeeping suspended for ... seconds` 줄의 시간만큼 보정합니다.
* 커널 시계는 suspend 동안 멈추므로 기준점이 없는 구간의 시각은 추측하지 않고 비워 둡니다.
* `Sort by time`(기본값: 켜짐)은 검색 결과를 환산한 커널 시각까지 포함해 시간순으로 정렬합니다. 끄면 파일 순서로 표시합니다.
  시각을 알 수 없는 줄(`dumpsys` 출력 등)은 파일 순서대로 맨 뒤에 나옵니다.
* 시각 표시는 `View > Time of kernel lines in filtered view`에서 끌 수 있습니다. 로그 파일의 내용과 검색 결과는 바뀌지 않습니다.
* 줄을 복사하면 표시된 `≈` 시각도 줄 앞에 함께 복사됩니다. 시각 표시를 껐거나 줄의 일부만 드래그했으면 원래 글자만 복사됩니다.
* 검색이 끝난 뒤 백그라운드에서 계산합니다. 커널 로그 줄이 처음 나온 검색에서는 로그 전체를 한 번 읽으므로 큰 파일은 몇 초 뒤에 시각이 표시되고 정렬됩니다.

### 선택한 줄 사이의 시간 차이

1. 검색 결과에서 줄을 두 개 이상 선택합니다. 드래그나 `Shift`+클릭은 연속된 줄, `Ctrl`+클릭은 떨어진 줄을 하나씩 선택하거나 해제합니다.
2. 마우스 오른쪽 메뉴에서 `Diff time`을 누르면 첫 줄부터 마지막 줄까지의 시간과, 줄마다 앞 줄/첫 줄과의 차이가 나옵니다.
3. 다른 곳에 공유하려면 복사해서 붙여 넣습니다.
    * `Copy`(`Ctrl+C`): 텍스트로 붙여 넣으면 열이 맞춰진 글로, 메일이나 문서, 스프레드시트에는 표로 들어갑니다.
    * `Copy image`: 메신저 등에 붙일 수 있는 그림으로 복사합니다. 그림에는 50줄까지 들어가고, 나머지는 줄 수만 표시합니다.

* 줄은 시간순으로 비교하며, 시각을 알 수 없는 줄은 제외하고 그 수를 표시합니다.
* 커널 줄끼리는 커널 시각으로 마이크로초까지 계산합니다. 그 사이에 suspend가 있었으면 환산한 시각을 사용하므로 suspend 시간도 포함됩니다.
* `≈`는 환산한 커널 시각이 들어간 값입니다.
* 실제 시각으로 환산할 수 없는 커널 줄만 선택하면 커널 시각의 차이를 보여 주며, 이때 suspend 시간은 포함되지 않는다고 표시합니다.

### 검색 결과에서 줄 빼기

1. 검색 결과에서 줄을 선택합니다. 드래그나 `Shift`+클릭, `Ctrl`+클릭으로 여러 줄을 선택할 수 있습니다.
2. 마우스 오른쪽 메뉴에서 `Remove from search results`를 누르고, 확인 창에서 `Remove`를 누릅니다.

* 검색 결과에서만 빠지고 로그 파일은 바뀌지 않습니다. 표시한 줄(mark)이면 표시도 함께 지워집니다.
* `Auto-refresh`로 검색이 갱신되어도 다시 나오지 않습니다. 새로 검색하거나 반복 구간을 다시 추가하면 나옵니다.
* `Input`을 `Search results`로 고른 AI 분석에서도 빠집니다.

### AI 패널

검색 창 아래의 AI 패널은 이 컴퓨터에 설치된 `claude`(Claude Code) 또는 `codex`(ChatGPT Codex)
명령을 실행합니다. 왼쪽이 프롬프트 입력 창, 오른쪽이 결과 창입니다.
사용하려면 해당 도구를 미리 설치하고 로그인해 두어야 합니다.

1. `AI`에서 도구를 고르면 설치 여부와 버전을 감지합니다. 새로 설치했다면 `Detect`를 누릅니다.
2. `Model`에서 모델을 고르거나 이름을 직접 입력합니다.
3. `Task`에서 할 일을 고릅니다.
    * `Prompt`: 프롬프트에 쓴 대로 질문 (기본값)
    * `Scenario analysis (USB)`: 프롬프트의 시나리오를 로그에서 찾아 분석 ([USB 시나리오 분석](#usb-시나리오-분석))
    * `로그에서 시퀀스 역추적`: 시나리오 없이 로그에서 동작을 찾아 분석 ([로그에서 시퀀스 역추적](#로그에서-시퀀스-역추적))
    * `이벤트에 대한 추천 키워드 생성`: 이벤트를 찾는 데 쓸 키워드를 `Keywords` 창에 추가 ([추천 키워드 생성](#추천-키워드-생성))
4. `Input`에서 사용할 로그 범위를 고릅니다. 모든 `Task`와 `Repetitions`에 적용됩니다. (`Faults`는 항상 로그 전체를 봅니다)
    * `No log`: 로그를 보내지 않음 (`Prompt`와 추천 키워드 생성의 기본값. 다른 `Task`를 고르면 `Main window`로 바뀜)
    * `Selected text`: 로그에서 선택한 부분 (`Prompt`와 추천 키워드 생성은 선택한 글자 그대로 최대 200,000자. 나머지는 선택한 부분이 있는 줄)
    * `Main window (whole log)`: 메인 창의 로그 전체. `Prompt`와 추천 키워드 생성에서는 AI가 로그 파일을 직접 읽음
    * `Search results`: 검색 결과 창에 보이는 줄. 키워드 검색 결과와 추가한 반복 구간도 포함. `Prompt`와 추천 키워드 생성은 화면과 같은 순서로 줄 번호와 환산한 커널 시각(`≈`)을 붙여 보냄 (최대 100,000줄)
5. 프롬프트를 쓰고 `Run` 또는 `Ctrl+Enter`로 실행합니다. (`로그에서 시퀀스 역추적`은 프롬프트 없이 실행)

시나리오 분석과 역추적에서 `Selected text`나 `Search results`를 고르면 그 줄만 분석합니다. `sfslog`의 줄은 검색 결과에 추가한 것(반복 구간)만 사용합니다.
`Search results`로 고르면 검색 결과에 추가한 반복 구간은 `[G1 2/3]`처럼 몇 번째 반복인지 표시해 보내므로, "G1의 1번째와 3번째를 비교해줘"처럼 요청할 수 있습니다.
USB와 관련 없어 보이는 줄도 logcat(`RADIO LOG`, `LAST LOGCAT` 포함)이나 커널 로그이면 포함합니다(20,000줄을 넘으면 USB 관련 줄만 사용).

`Input`이 `No log`가 아니면 로그 내용을 외부 AI 서비스로 보내므로 민감한 로그는 주의하세요.
AI는 읽기 전용으로 실행되며, 질문은 매번 독립적입니다(이전 대화를 이어가지 않음).
패널은 `View > AI panel`에서 숨길 수 있습니다.

### USB 시나리오 분석

AI 패널에서 안드로이드 로그(dumpState/bugreport, logcat, 커널 로그)를 USB 관점으로 분석합니다.

1. `Scenario`에서 시나리오를 고르거나, `직접 입력`을 고르고 프롬프트에 시나리오를 적습니다.
2. `Task`가 `Scenario analysis (USB)`인지 확인하고 `Input`에서 분석할 범위를 고른 뒤 `Run`을 누릅니다.
3. 시나리오가 여러 번 나오면 목록에서 분석할 것을 고릅니다. `Ctrl`+클릭이나 `Shift`+클릭으로 여러 개를 고르면 하나씩 차례로 분석합니다.
4. `Sequence diagram`과 `Log steps` 버튼으로 결과를 봅니다. 단계나 줄 번호를 누르면 원본 로그의 해당 줄로 이동합니다.
   여러 개를 분석했으면 창 위쪽 목록에서 볼 구간을 바꿉니다.

한 번 찾은 구간과 분석 결과는 탭을 닫을 때까지 남아 있어, 다시 찾지 않고 목록에서 고를 수 있습니다.

* `Sequences...` 버튼은 마지막으로 찾은 구간 목록을 다시 엽니다. `Analysed`가 `Yes`인 구간은 AI를 쓰지 않고 바로 보여주고, 나머지만 새로 분석합니다.
* 같은 로그, 시나리오, `Input`, AI 모델로 `Run`을 다시 눌러도 이 목록이 바로 나옵니다. 처음부터 다시 찾으려면 `Search again`을 누릅니다.
* 분석은 구간마다 AI에 따로 요청하므로, 많이 고를수록 시간과 토큰이 늘어납니다. 도중에 멈추거나 실패해도 끝난 구간의 결과는 남습니다.

결과는 임시 폴더의 `custom_glogg/<날짜시각>_<시나리오>_<임의 문자>/`에도 저장되며 자동으로 지워지지 않습니다.

| 파일 | 내용 |
|---|---|
| `sequence.svg` | 레이어별 시퀀스 다이어그램 |
| `sequence.mmd` | 같은 다이어그램의 Mermaid 코드(Notion 등에 붙여넣기용) |
| `report.html`, `report.md` | 시각 / Layer / 함수별 로그 단계, 구간별 소요 시간, 반복 구간, 예상 시나리오(역추적일 때), 확인하지 못한 것 |

### 추천 키워드 생성

특정 이벤트(예: USB 연결 끊김, 진동 시작)가 언제, 몇 번 일어났는지 찾을 키워드를 AI가 만듭니다. 앞뒤 과정이나 주기적인 상태 출력이 아니라, 이벤트가 일어난 순간의 줄만 찾도록 요청합니다.

1. `Task`에서 `이벤트에 대한 추천 키워드 생성`을 고릅니다. `Scenario` 목록이 `Event` 목록으로 바뀝니다.
2. `Event`에서 이벤트를 고르거나 프롬프트에 직접 씁니다. 목록에는 `Repetitions` 옆에서 고른 관점의 추천 이벤트가 나옵니다.
3. `Input`을 고르고 `Run`을 누릅니다. `No log`이면 AI가 아는 내용만으로 만들고, 로그를 고르면 그 로그에 실제로 나오는 표현에 맞춰 만듭니다.
4. 키워드(최대 8개)가 `Keywords` 창 목록 끝에 추가되고 선택된 상태가 됩니다. comment는 `[AI]`로 시작합니다. 검색할 것을 체크하고 `Search`를 누릅니다.

* 로그를 고르면 결과 창에 키워드마다 맞는 줄 수를 표시합니다(대소문자 구분). 하나도 없으면 `not in the log`, 1,000줄이 넘으면 `probably not only this event`가 붙습니다. 세는 도중에 멈춰도 키워드는 추가됩니다.
* 이미 목록에 있는 키워드, 잘못된 정규식, 모든 줄에 맞는 정규식은 추가하지 않습니다.
* 키워드 파일에는 `Save`를 눌러야 저장됩니다. 필요 없으면 추가된 직후 선택된 상태에서 `Delete`로 지웁니다.

### 로그에서 시퀀스 역추적

어떤 동작을 한 로그인지 모를 때 사용합니다. `Task`에서 `로그에서 시퀀스 역추적`을 고르고 `Run`을 누르면
AI가 USB 로그에서 의미 있는 동작 구간을 최대 15개 찾습니다. 여러 개면 목록에서 하나 이상을 고릅니다. 고르는 방법과 결과를 다시 쓰는 방법은 [시나리오 분석](#usb-시나리오-분석)과 같습니다.
시나리오 분석과 같은 다이어그램과 로그 단계에 더해, **예상 시나리오**를 확신도, 이유, 근거 로그와 함께 알려줍니다.
이 모드에서는 프롬프트에 적힌 내용을 보내지 않습니다.

### 반복 구간 찾기

* `Repetitions` 버튼은 `Input`에서 고른 범위(`No log`이면 로그 전체)에서, 버튼 옆 목록에서 고른 [관점](#반복을-찾을-관점)의 로그(기본값: `USB`)에 반복되는 구간을 찾습니다. AI를 쓰지 않으므로 로그가 외부로 전송되지 않습니다.
  결과는 창에 표시하고 임시 폴더의 `custom_glogg/<날짜시각>_repetitions_<관점>_<임의 문자>/`에 `repetitions.html`, `repetitions.md`로 저장합니다.
* 시나리오 분석과 역추적에서는 분석 구간의 반복을 리포트의 `반복 구간`에 넣고, 다이어그램에는 한 번만 그려 `반복 ×횟수`로 묶습니다.
  횟수와 간격은 glogg가 계산하고, AI는 정상 여부와 추정 원인만 설명합니다.
* 숫자만 다른 같은 로그가 한 모듈에서 같은 순서로 3회 이상(한 줄이면 5회 이상) 이어지면 반복으로 봅니다.
  반복 중간에 다른 로그가 끼면 구간이 나뉘고, 5분 넘게 떨어진 것은 이어진 반복으로 보지 않습니다.
* 표의 `줄 수`와 `반복되는 줄`에 한 묶음의 줄이 나옵니다(10줄까지, 전체는 표 아래의 로그 원문). 숫자와 주소는 `#`으로 표시합니다.
* `Repetitions` 결과의 `추천 보기`는 여러 모듈에서 비슷한 횟수로, 거의 일정한 시간 차이를 두고 함께 일어난 반복을 하나로 묶어 보여줍니다.
  시각만 보고 추정하므로 관계없는 로그가 묶일 수 있습니다. 모듈별 반복은 그 아래에 따로 나옵니다.
* 결과 창 위쪽 목록에서 구간을 체크하고 `Add to search results`를 누르면 그 줄들이 검색 결과에 추가됩니다(처음에는 모두 체크됨).
  * 구간을 펼치면 회차별로 체크할 수 있어, 반복 전체 대신 일부 회차만 추가할 수 있습니다.
    회차가 많으면 `Shift`/`Ctrl`+클릭으로 여러 줄을 선택한 뒤 오른쪽 클릭 메뉴에서 한꺼번에 체크하거나 해제합니다.
  * `Keep the current results`: 기존 검색 결과를 그대로 두고, 이미 있는 줄은 빼고 추가합니다.
  * `Clear them first`: 기존 검색 결과를 지우고 추가합니다(표시한 줄(mark)은 유지).
  * 추가된 줄에는 구간별 색과 함께 `R3 2/6`(R3의 6회 중 2번째 반복)처럼 표시됩니다. 반복이 바뀔 때마다 색의 밝기가 번갈아 바뀝니다.
  * 한 줄이 여러 구간에 있으면 목록에서 위에 있는 구간으로 표시합니다. 새로 검색하면 추가한 줄은 사라집니다.
  * `sfslog`에만 있는 구간(여러 모듈에 걸친 묶음 포함)도 추가되며, `G1 2/3 sfslog.0`처럼 파일 이름이 함께 나옵니다. 줄 번호는 그 파일의 번호입니다.
    열린 로그에 없는 줄이므로 눌러도 메인 창은 이동하지 않고, 표시(mark)할 수 없습니다. AI 분석에는 `Input`을 `Search results`로 고르면 함께 쓰입니다.
* USB 연결은 로그가 조금씩 달라도 60초 이내 간격으로 3회 이상 끊기면 `USB 연결 끊김/재연결`로 표시합니다.

### Crash, ANR, watchdog, kernel panic, deadlock 찾기

`Faults` 버튼은 열린 로그 전체에서 아래 문제를 찾아 원인과 의미를 설명합니다. AI를 쓰지 않으므로 로그가 외부로 전송되지 않습니다.

| 종류 | 찾는 것 | 알려주는 것 |
|---|---|---|
| Kernel panic | `Kernel panic`, Oops, `BUG`, KASAN, SError | 오류의 의미, 접근한 주소의 의미(NULL, 해제된 메모리 등), 실패한 함수(pc/lr), 실행 중이던 프로세스, call trace, 의심 모듈 |
| Watchdog | Framework의 `WATCHDOG KILLING SYSTEM PROCESS`와 예비 경고, 커널의 soft/hard lockup, RCU stall, watchdog bark/bite | 멈춘 스레드나 CPU, 기다리던 lock, 의심 모듈 |
| App crash | `FATAL EXCEPTION`, `am_crash`, `DROPBOX`의 crash 기록 | 예외의 의미, 실제 원인인 마지막 `Caused by`, 앱 코드의 첫 위치(파일:줄) |
| Native crash | `Fatal signal`, `DEBUG`의 backtrace, tombstone 파일 | signal과 주소의 의미, abort message, 시스템 라이브러리를 제외한 첫 `.so`와 함수 |
| ANR | `ANR in`, `am_anr`, ANR 파일 | 응답하지 못한 종류(입력, broadcast, service 등), 그때 main thread가 하던 일(lock, binder, idle 등)과 위치 |
| Low memory | 사용 중이던 프로세스의 강제 종료(`lmkd`, 커널 OOM) | 종료된 프로세스와 중요도(`oom_score_adj`), 확보한 메모리 |
| Deadlock | 스레드 덤프(ANR 파일)에서 서로 기다리는 스레드, 커널 hung task, lockdep 경고, 1초 이상의 `Long monitor contention` | 스레드별로 기다리는 lock과 위치, 잡고 있는 lock과 위치(파일:줄), 의심 모듈 |

* `Found`는 로그에 분명히 나온 것, `Suspected`는 가능성만 있는 것입니다. 예를 들어 lock을 오래 기다렸지만 서로 기다리는 관계가 보이지 않으면 `Suspected`입니다.
* 의심 모듈은 stack과 lock에 나온 이름으로 추정한 것입니다.
* dumpState를 열면 같은 폴더의 `anr_*` 파일(최근 20개, 각 50MB까지)도 자동으로 함께 분석합니다. 같은 ANR이 로그에도 있으면 하나로 합치고, 파일에만 있으면 줄 번호를 `파일 이름:줄`로 표시합니다. 이 줄은 열린 로그에 없으므로 눌러도 이동하지 않습니다.
* 같은 문제가 여러 곳(main, crash, events 버퍼 등)에 있으면 한 번만 표시합니다.
* `oom_score_adj`가 900 이상인 백그라운드 앱의 종료는 정상 동작이므로 `Low memory`로 표시하지 않습니다.
* 재부팅 기록(`KP`, `DP`)과 `ro.boot.bootreason`에 panic이나 watchdog이 있으면 함께 표시합니다.
* logcat에는 lock의 이름과 잡은 위치가 모두 나오지 않는 경우가 많습니다. 같은 시각의 ANR 파일(`/data/anr`)을 열고 `Faults`를 누르면 정확한 위치를 볼 수 있습니다.
* 목록을 더블클릭하거나 줄 번호를 누르면 메인 창이 그 줄로 이동합니다. `Add to search results`는 선택한 문제의 주요 로그를 검색 결과에 추가합니다.
* `Explain with AI`를 누를 때만 그 문제의 주요 로그와 주변 로그를 AI 패널에서 고른 AI에 보내 더 자세한 설명을 받습니다. 답은 AI 패널의 결과 창에 나옵니다.
* 결과는 임시 폴더의 `custom_glogg/<날짜시각>_faults_<임의 문자>/`에 `faults.html`, `faults.md`로 저장합니다.

### 반복을 찾을 관점

`Repetitions` 버튼 옆의 목록에서 어떤 로그의 반복을 찾을지 고릅니다. 고른 관점에 맞는 [추천 시나리오](#시나리오-목록과-참고-사항)가 `Scenario` 목록에도 추가됩니다. 시나리오 분석과 역추적은 항상 USB 로그만 사용합니다.

| 관점 | 사용하는 줄 | 모듈을 나누는 기준 |
|---|---|---|
| `USB` (기본값) | USB 관련 줄 | USB 드라이버, HAL, Framework의 모듈 |
| `Vibrator`, `Battery`, `Audio`, `Wi-Fi`, `Bluetooth`, `Thermal` | logcat과 커널 로그에서 태그나 내용이 정규식에 맞는 줄 | logcat은 태그, 커널 로그는 메시지 앞의 함수나 드라이버 이름 |
| `All` | logcat과 커널 로그 전체 | 위와 같음 |

관점은 실행 파일과 같은 폴더의 `repetition.txt`에서 읽습니다. 다시 빌드하지 않아도 줄을 추가하거나 고칠 수 있고, 목록을 열 때마다 다시 읽습니다.
한 줄에 하나씩 `이름|정규식` 형식입니다. 첫 번째 `|`에서만 나누므로 정규식에도 `|`를 쓸 수 있고, 대소문자는 구분하지 않습니다.

    Battery|batter|charger|fuelgauge
    Camera|camera|cam_sensor

* `USB`, `Vibrator`, `All`은 프로그램에 들어 있어 파일에 없어도 항상 나옵니다. `Vibrator`의 정규식을 바꾸려면 파일에 `Vibrator|정규식` 줄을 추가합니다.
* 나머지 관점은 파일이 있으면 파일에 적힌 것만, 파일이 없으면 기본 관점이 나옵니다.

  | 관점 | 파일이 없음 | 파일은 있지만 그 줄이 없음 |
  |---|---|---|
  | `USB`, `Vibrator`, `All` | 나옴 | 나옴 |
  | `Battery`, `Audio`, `Wi-Fi`, `Bluetooth`, `Thermal` | 나옴 | 안 나옴 |

  안 쓰는 관점은 파일에서 그 줄을 지우면 목록에서 빠집니다.
* `Input`에서 범위를 골라도 `USB`와 `All`이 아닌 관점은 그 범위에서 정규식에 맞는 줄만 사용합니다.
* 정규식이 잘못된 관점은 고를 수 없으며, 목록에서 마우스를 올리면 이유가 나옵니다.
* 내용에 그 단어가 있으면 다른 모듈의 줄도 포함됩니다. 예를 들어 `Audio`에 진동 서비스의 줄이 나올 수 있습니다.
* 커널 로그에는 모듈 이름이 따로 없으므로 메시지의 첫 단어로 추정합니다(`sec_bat_...`는 `sec_bat`, `max77705_...`는 `max77705`).
* 반복이 200개를 넘으면 줄 수가 많은 것부터 200개만 표시하고, 뺀 개수를 알려 줍니다. 묶음도 표시한 반복에서만 찾습니다.
* 배터리처럼 원래 주기적으로 나오는 로그가 많으면, 결과 목록의 `Times`나 `Lines` 제목을 눌러 많은 순으로 정렬해 보세요. 다시 누르면 순서가 반대가 되고, `#`을 누르면 처음 순서로 돌아갑니다.
* `USB 연결 끊김/재연결` 반복은 `USB`와 `All`에서만 찾습니다.

### 시나리오 목록과 참고 사항

시나리오 목록은 실행 파일과 같은 폴더의 `scenario.txt`에서 읽습니다. 목록을 열 때마다 다시 읽습니다.

    표시 이름1|시나리오1
    PC에 MTP로 연결|단말을 MTP(파일 전송) 모드로 PC에 연결
    [Battery]
    유선 충전 시작|단말에 유선 충전기를 연결하여 충전이 시작됨

그 아래에는 `Repetitions` 옆에서 고른 [관점](#반복을-찾을-관점)에 맞는 추천 시나리오가 `── 추천: USB ──` 제목과 함께 자동으로 추가됩니다. `All`을 고르면 모든 관점의 추천이 나옵니다.

* 추천은 `USB`, `Vibrator`, `Battery`, `Audio`, `Wi-Fi`, `Bluetooth`, `Thermal`에 내장되어 있어 파일이 없어도 나옵니다. 위에 이미 있는 이름은 다시 나오지 않습니다.
* 추천을 바꾸거나 직접 만든 관점에 추가하려면 `scenario.txt`에 `[관점 이름]` 줄을 쓰고 그 아래에 시나리오를 적습니다. 그 관점의 내장 추천은 파일에 적은 것으로 바뀝니다. 항상 보일 시나리오는 첫 `[관점 이름]` 줄보다 위에 적습니다.
* 시나리오 분석은 USB만 지원합니다. 다른 관점의 추천을 고르면 `Task`가 `Prompt`로 바뀌고 로그에서 그 시나리오를 찾아 달라는 질문이 채워집니다. `Input`에서 로그를 고르고 실행합니다.
* 추천 이벤트를 바꾸려면 같은 방법으로 `[USB 이벤트]`처럼 관점 이름 뒤에 ` 이벤트`를 붙인 줄을 씁니다.
* 시나리오에 `잠금해제`처럼 화면 잠금에 대한 말이 있으면 화면 잠금/해제 로그도 함께 분석합니다.

알아둘 점:

* 로그 원문은 AI가 고른 줄 번호로 glogg가 파일에서 직접 가져오므로 바뀌거나 생략되지 않습니다. 단계 선택과 설명은 AI가 하므로 확인이 필요합니다.
* 다이어그램에는 드라이버, USB HAL, USB Framework 레인이 항상 함께 나옵니다. 로그가 없는 레인은 `(로그 없음)`으로 표시합니다.
  다른 모듈의 로그로 AI가 추정한 레인은 `(로그 없음, 추정)`으로 표시합니다.
* dumpState의 logcat은 보통 1~2시간만 남습니다. dumpState와 같은 폴더에 `sfslog.0`, `sfslog.1`(`.gz` 그대로도 가능)이 있으면
  자동으로 함께 사용하여 더 오래된 프레임워크 로그까지 분석합니다.
* 커널 시각은 양쪽 로그에 모두 남은 USB 이벤트 등을 기준으로 logcat 시각으로 환산하고 `≈`를 붙입니다. 커널 로그에 `!@Sync` 줄이 있으면 그 시각을 우선합니다. 기준점은 [커널 로그 시각](#커널-로그-시각과-시간순-정렬)과 같습니다.
* 정확히 환산할 수 없는 줄은 커널 시각을 `[초]`로 표시하고, 구간 목록과 리포트의 `구간`에는 가능한 실제 시각의 범위를 함께 표시합니다. 예: `[164724.282073] (12-25 19:12 ~ 12-25 19:56)`. 범위는 앞뒤 기준점과 dumpState의 `Uptime`(부팅 시각)으로 계산합니다.
* 이전 부팅의 커널 로그(`last_kmsg`)도 그 안에 시각이 있으면 환산하고, 없으면 언제 이전인지만 표시합니다.
* 로그에 시간대를 알 수 있는 정보가 없으면 UTC 시각은 이 PC의 시간대로 바꾸며, 리포트의 기준점에 `time zone of this computer`로 표시합니다.
* USB 관련 줄만 추려 외부 AI 서비스로 보냅니다. 너무 길면(30만 자) 일부를 빼고 보내며, 뺀 줄 수를 결과 창에 표시합니다. 검색 결과에 추가한 반복 구간은 가능한 한 끝까지 남깁니다.

### 단축키

| 키 | 동작 |
|---|---|
| `j` / `k` | 선택을 아래 / 위로 이동 (앞에 숫자를 입력하면 그만큼) |
| `h` / `l` | 왼쪽 / 오른쪽으로 스크롤 |
| 숫자 + `g` | 해당 줄로 이동 (숫자가 없으면 첫 줄) |
| `G` | 마지막 줄로 이동 |
| `/`, `?` | QuickFind를 아래 / 위 방향으로 시작 |
| `n` / `N` | 이전 QuickFind를 같은 방향 / 반대 방향으로 반복 |
| `*` / `#` | 선택한 단어를 아래 / 위 방향으로 찾기 |
| `m` | 선택한 줄의 마크 설정·해제 (왼쪽 여백 클릭도 가능) |
| `[` / `]` | 하단 창에서 이전 / 다음 마크로 이동 |
| `V` | 하단 창 표시 방식 전환 |
| `f` | 파일 끝 추적 켜기·끄기 |
| `Space` | 상단 창과 하단 창 사이의 포커스 전환 |
| `+` / `-` | 상단 창 크기 조절 |

### 명령줄 옵션

`custom_glogg [옵션] [파일...]`

| 옵션 | 동작 |
|---|---|
| `-s`, `--load-session` | 이전 세션 복원 (파일을 지정하지 않으면 기본값) |
| `-n`, `--new-session` | 이전 세션을 복원하지 않음 (파일을 지정하면 기본값) |
| `-m`, `--multi` | 여러 인스턴스를 동시에 실행 |
| `-d`, `--debug` | 디버그 출력 (`-dddd`처럼 반복하면 더 자세히) |
| `-v`, `--version` | 버전 출력 |
| `-h`, `--help` | 도움말 출력 |

### build.sh로 빌드

```
./build.sh linux [debug]   # dist/linux/custom_glogg
./build.sh win [debug]     # dist/win/custom_glogg.exe (Docker 필요)
./build.sh clean           # 빌드 결과 삭제
```

Linux 빌드는 호스트에 Qt5와 Boost가 없으면 Docker를 사용합니다.
`scenario.txt`와 `repetition.txt`도 실행 파일 옆에 복사합니다. 이미 있으면 고친 내용을 지키기 위해 덮어쓰지 않습니다.

## 진행 상황 (2026-12-30 기준)

원본 glogg에 추가하거나 고친 내용입니다.

| 항목 | 상태 | 주요 소스 |
|---|---|---|
| 이름과 설정 저장 위치를 custom_glogg로 변경 | 완료 | `glogg.pro`, `src/main.cpp`, `src/persistentinfo.cpp` |
| `build.sh`로 Linux / Windows 빌드 | 완료 | `build.sh`, `docker/` |
| 버그 수정 (아래 목록) | 완료 | `src/data/`, `src/mainwindow.cpp` |
| CP949/EUC-KR 인코딩 | 완료 | `src/data/logdata.cpp`, `src/mainwindow.cpp` |
| AI 패널 (Claude Code / Codex, 모델 선택, 감지) | 완료, Codex 실행은 미확인 | `src/aipanel.*`, `src/aicli.*` |
| USB 로그 추출, 커널 시각 환산, `sfslog` 자동 사용 | 완료 | `src/usblogextractor.*`, `src/logclock.*`, `src/gzip.*` |
| 시나리오 목록과 USB 시나리오 분석 | 완료 | `src/scenariolist.*`, `src/usbanalysis.*` |
| 모듈별 추천 시나리오 | 완료, 실제 AI로는 미확인 | `src/scenariolist.*`, `src/aipanel.*` |
| 여러 구간을 골라 차례로 분석, 찾은 구간과 분석 결과 재사용 | 완료, 실제 AI로는 미확인 | `src/aipanel.*`, `src/analysisview.*` |
| 시퀀스 다이어그램, 로그 단계 리포트 | 완료 | `src/sequencediagram.*`, `src/analysisreport.*`, `src/analysisview.*` |
| 반복 구간 찾기, 여러 모듈에 걸친 묶음 추천 | 완료 | `src/repetition.*`, `src/analysisreport.*` |
| 반복을 찾을 관점 선택 (USB, Vibrator, Battery 등), 횟수순 정렬 | 완료 | `src/repetitiontopic.*`, `repetition.txt`, `src/usblogextractor.*`, `src/analysisview.*` |
| 반복 구간을 검색 결과에 추가 (회차 선택, `sfslog`의 줄 포함) | 완료 | `src/logsection.h`, `src/analysisview.*`, `src/filteredview.*`, `src/data/logfiltereddata.*` |
| 추가한 반복 구간을 회차 표시와 함께 AI 분석에 사용 | 완료, 실제 AI의 회차 비교는 미확인 | `src/crawlerwidget.*`, `src/usbanalysis.*`, `src/aicli.*` |
| 검색 결과에서 줄 빼기 | 완료 | `src/filteredview.*`, `src/data/logfiltereddata.*` |
| Crash, ANR, watchdog, kernel panic, deadlock, 메모리 부족 찾기와 설명 | 완료, 실제 로그로는 ANR과 lock 대기만 확인, 실제 AI로는 미확인 | `src/faultdetector.*`, `src/analysisview.*`, `src/aipanel.*` |
| 로그에서 시퀀스 역추적, 예상 시나리오 | 완료 | `src/usbanalysis.*`, `src/aipanel.*` |
| 이벤트에 대한 추천 키워드 생성, 키워드별 줄 수 표시 | 완료, 로그를 지정한 실제 AI 실행은 미확인 | `src/keywordsuggestion.*`, `src/keywordcounter.*`, `src/aipanel.*` |
| 키워드 파일 로딩/저장/검색 (최대 20개 동시 검색, 키워드별 색) | 완료 | `src/keywordlist.*`, `src/keywordpanel.*`, `src/keywordhighlighter.*` |
| 검색 결과의 커널 로그 시각, 시간순 정렬 | 완료 | `src/lineclock.*`, `src/linetimes.*`, `src/data/logfiltereddata.*` |
| 선택한 줄 사이의 시간 차이, `Ctrl`+클릭 선택 | 완료 | `src/timediff.*`, `src/timediffdialog.*`, `src/selection.*` |

수정한 버그:

* 줄 위치 인덱스가 바뀐 뒤에도 해제되거나 이동한 메모리를 캐시가 가리키던 문제
* 인덱스 블록을 줄인 뒤 옛 주소로 위치를 계산하던 문제
* 줄바꿈 없이 끝난 파일이 4GB 경계를 넘어 커질 때 줄 위치가 틀어지던 문제
* 파일을 다시 읽거나 파일이 잘리는 순간 없는 줄의 위치를 읽던 문제
* 파일을 열지 않은 상태에서 `Encoding` 메뉴를 고르면 종료되던 문제
* 긴 로그를 AI에 보낼 때 반복되는 줄 대신 다른 줄이 빠지던 문제
* QuickFind(`/`)에서 `.` 같은 특수 문자를 입력하면 입력칸에 `\`가 계속 추가되던 문제
* suspend 직전의 커널 로그를 suspend 뒤의 기준점으로 환산하여 그 시간만큼 늦게 표시하던 문제
* `!@Sync`가 없고 USB 재연결이 많은 로그에서 시각 계산이 오래 걸리고 중지되지 않던 문제

확인한 것:

* 단위 테스트 163개와 통합 테스트 27개(검색 결과 순서와 복사 5개, QuickFind 입력 4개, 여러 구간 분석 3개, 추천 시나리오 1개, 키워드 줄 수 1개, `Faults` 1개 포함) 통과, Linux와 Windows 빌드 성공
* 실제 dumpState와 `sfslog`로 Claude Code 분석을 실행하여 리포트의 로그가 원본과 같은지 비교
* 실제 dumpState(약 265만 줄)에서 키워드 20개 동시 검색: 약 5초(5개는 약 2초), 찾은 줄 수는 `grep`과 같음
* 실제 dumpState와 `sfslog`에서 관점별 반복 찾기: 관점마다 약 6~10초. 찾은 반복은 `USB` 28개, `Vibrator` 67개, `Battery` 167개, `Audio` 44개, `Bluetooth` 165개, `Thermal` 13개이고, `Wi-Fi`와 `All`은 200개를 넘어 일부 생략
* "USB 연결 끊김" 이벤트의 추천 키워드를 실제 Claude Code로 한 번 생성(`No log`): 6개 중 3개가 실제 dumpState의 줄과 맞음
* 실제 dumpState(약 265만 줄)에서 키워드 8개의 줄 수 세기: 약 2초, 확인한 2개의 줄 수는 `grep`과 같음
* 실제 dumpState(약 265만 줄)에서 `Faults`: 1초 이상의 lock 대기 2건(77초, 115초)을 찾고, ANR 1건은 로그와 같은 폴더의 ANR 파일에 모두 있어 하나로 표시. 잘못 찾은 crash, watchdog, panic은 없고, 정상인 백그라운드 앱 종료 103건은 표시하지 않음. 찾는 데 걸린 시간은 약 1.8초(로그 읽기 제외)

아직 확인하지 못한 것과 한계:

* Windows 실행 파일은 빌드만 확인했고 실행해 보지 않음
* Codex는 로그인이 만료되어 실제 분석을 실행해 보지 않음
* 추가한 반복 구간을 회차별로 비교하는 질문과, 로그를 지정한 추천 키워드 생성은 AI에 보내는 내용까지만 확인했고 실제 AI의 답은 확인하지 않음
* 여러 구간을 골라 분석하는 기능은 가짜 AI 프로그램으로만 확인하고, 실제 AI로는 실행하지 않음
* crash, watchdog, kernel panic, deadlock, 사용 중이던 앱의 메모리 부족 종료는 실제 로그가 없어 표준 형식대로 만든 로그로만 확인함. 제조사가 형식을 바꾼 로그는 찾지 못할 수 있음
* `USB 연결 끊김/재연결` 반복은 해당하는 실제 로그가 없어 단위 테스트로만 확인
* `USB`가 아닌 관점은 단어로 줄을 고르므로 관계없는 모듈의 반복이 섞일 수 있고, 커널 로그의 모듈 이름은 추정한 것임
* 확인에 사용한 로그에는 분석 구간의 USB HAL 로그가 없어, HAL 레인은 다른 모듈의 로그로 추정하거나 비어 있음
* 로그가 길면 오래된 줄부터 AI에 보내지 않으므로, 오래된 동작은 분석 목록에서 빠질 수 있음
* 따로 저장한 `adb logcat` 파일은 자동으로 합치지 않음

## Download

Installers, binaries and source tarballs are available at https://glogg.bonnefon.org/download.html.

## Requirements

* GCC version 4.8.0 or later
* Qt libraries (version 5.6.0 or later)
* Boost "program-options" development libraries
* Markdown HTML processor (optional, to generate HTML documentation)

glogg version 0.9.X still support older versions of gcc and Qt if you need to
build on an older platform.

## Building

The build system uses qmake. Building and installation is done this way:

```
tar xzf glogg-X.X.X.tar.gz
cd glogg-X.X.X
qmake
make
make install INSTALL_ROOT=/usr/local (as root if needed)
```

`qmake BOOST_PATH=/path/to/boost/` will statically compile the required parts of
the Boost libraries whose source are found at the specified path.
The path should be the directory where the tarball from www.boost.org is
extracted.
(use this method on Windows or if Boost is not available on the system)

The documentation is built and installed automatically if 'markdown'
is found.

## Tests

The tests are built using CMake (3.5 or later), and require Qt5 and Google Mock.
`GMOCK_HOME` is not needed if Google Mock is installed on the system (e.g. the
`libgmock-dev` package on Ubuntu).

```
cd tests
mkdir build
cd build
export QT_DIR=/path/to/qt/if/non/standard
export GMOCK_HOME=/path/to/gmock
cmake ..
make
./glogg_tests
```

## Contact

Please visit glogg's website: http://glogg.bonnefon.org/

The development mailing list is hosted at http://groups.google.co.uk/group/glogg-devel
