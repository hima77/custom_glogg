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
| AI 패널 | 검색 창 아래에서 Claude Code 또는 ChatGPT Codex에 로그에 대해 질문 |
| USB 시나리오 분석 | 안드로이드 로그에서 USB 시나리오를 찾아 시퀀스 다이어그램과 로그 단계 리포트 생성 |
| 시퀀스 역추적 | 시나리오를 몰라도 USB 로그에서 동작 구간을 찾아 같은 결과를 만들고 예상 시나리오를 제시 |
| 반복 구간 찾기 | USB 로그에서 반복되는 구간의 횟수와 간격을 계산 (AI 없이도 사용 가능) |
| 색상 필터 | 정규식별 글자색·배경색 지정 (먼저 맞는 필터를 적용) |
| 실시간 추적 | 파일 변경 자동 감지, `tail -f` 방식 추적, 잘린(truncate) 파일 감지 |
| 오버뷰 | 오른쪽 막대에 매치와 마크 위치 표시, 클릭해서 이동 |
| 인코딩 | 자동 감지(ASCII, UTF-8, BOM이 있는 UTF-16), 수동 선택: ISO-8859-1, UTF-8, UTF-16LE/BE, CP1251, CP1252, Big5, GB18030, Shift_JIS, KOI8-R, CP949/EUC-KR |
| 단일 인스턴스 | 이미 실행 중이면 그 창에서 파일을 엶 |

CP949/EUC-KR 파일은 자동으로 감지되지 않으므로 `Encoding` 메뉴에서 직접 선택해야 합니다.

### AI 패널

검색 창 아래의 AI 패널은 이 컴퓨터에 설치된 `claude`(Claude Code) 또는 `codex`(ChatGPT Codex)
명령을 실행합니다. 왼쪽이 프롬프트 입력 창, 오른쪽이 결과 창입니다.
사용하려면 해당 도구를 미리 설치하고 로그인해 두어야 합니다.

1. `AI`에서 도구를 고르면 설치 여부와 버전을 감지합니다. 새로 설치했다면 `Detect`를 누릅니다.
2. `Model`에서 모델을 고르거나 이름을 직접 입력합니다.
3. `Send`에서 AI에 보낼 로그 범위를 고릅니다.
    * `Prompt only`: 프롬프트만 보냄 (기본값)
    * `Selected text`: 로그에서 선택한 텍스트를 함께 보냄 (최대 200,000자)
    * `Whole file`: AI가 로그 파일을 직접 읽음
    * `Scenario analysis (USB)`: 프롬프트의 시나리오를 USB 로그에서 찾아 분석 ([USB 시나리오 분석](#usb-시나리오-분석))
    * `로그에서 시퀀스 역추적`: 시나리오 없이 USB 로그에서 동작을 찾아 분석 ([로그에서 시퀀스 역추적](#로그에서-시퀀스-역추적))
4. 프롬프트를 쓰고 `Run` 또는 `Ctrl+Enter`로 실행합니다. (`로그에서 시퀀스 역추적`은 프롬프트 없이 실행)

`Prompt only`를 제외한 나머지는 로그 내용을 외부 AI 서비스로 보내므로 민감한 로그는 주의하세요.
AI는 읽기 전용으로 실행되며, 질문은 매번 독립적입니다(이전 대화를 이어가지 않음).
패널은 `View > AI panel`에서 숨길 수 있습니다.

### USB 시나리오 분석

AI 패널에서 안드로이드 로그(dumpState/bugreport, logcat, 커널 로그)를 USB 관점으로 분석합니다.

1. `Scenario`에서 시나리오를 고르거나, `직접 입력`을 고르고 프롬프트에 시나리오를 적습니다.
2. `Send`가 `Scenario analysis (USB)`인지 확인하고 `Run`을 누릅니다.
3. 시나리오가 여러 번 나오면 목록에서 분석할 것을 고릅니다.
4. `Sequence diagram`과 `Log steps` 버튼으로 결과를 봅니다. 단계나 줄 번호를 누르면 원본 로그의 해당 줄로 이동합니다.

결과는 임시 폴더의 `custom_glogg/<날짜시각>_<시나리오>_<임의 문자>/`에도 저장되며 자동으로 지워지지 않습니다.

| 파일 | 내용 |
|---|---|
| `sequence.svg` | 레이어별 시퀀스 다이어그램 |
| `sequence.mmd` | 같은 다이어그램의 Mermaid 코드(Notion 등에 붙여넣기용) |
| `report.html`, `report.md` | 시각 / Layer / 함수별 로그 단계, 구간별 소요 시간, 반복 구간, 예상 시나리오(역추적일 때), 확인하지 못한 것 |

### 로그에서 시퀀스 역추적

어떤 동작을 한 로그인지 모를 때 사용합니다. `Send`에서 `로그에서 시퀀스 역추적`을 고르고 `Run`을 누르면
AI가 USB 로그에서 의미 있는 동작 구간을 최대 15개 찾습니다. 여러 개면 목록에서 하나를 고릅니다.
시나리오 분석과 같은 다이어그램과 로그 단계에 더해, **예상 시나리오**를 확신도, 이유, 근거 로그와 함께 알려줍니다.
이 모드에서는 프롬프트에 적힌 내용을 보내지 않습니다.

### 반복 구간 찾기

* `Repetitions` 버튼은 로그 전체의 USB 로그에서 반복되는 구간을 찾습니다. AI를 쓰지 않으므로 로그가 외부로 전송되지 않습니다.
  결과는 창에 표시하고 임시 폴더의 `custom_glogg/<날짜시각>_repetitions_<임의 문자>/`에 `repetitions.html`, `repetitions.md`로 저장합니다.
* 시나리오 분석과 역추적에서는 분석 구간의 반복을 리포트의 `반복 구간`에 넣고, 다이어그램에는 한 번만 그려 `반복 ×횟수`로 묶습니다.
  횟수와 간격은 glogg가 계산하고, AI는 정상 여부와 추정 원인만 설명합니다.
* 숫자만 다른 같은 로그가 한 모듈에서 같은 순서로 3회 이상(한 줄이면 5회 이상) 이어지면 반복으로 봅니다.
  반복 중간에 다른 로그가 끼면 구간이 나뉘고, 5분 넘게 떨어진 것은 이어진 반복으로 보지 않습니다.
* USB 연결은 로그가 조금씩 달라도 60초 이내 간격으로 3회 이상 끊기면 `USB 연결 끊김/재연결`로 표시합니다.

### 시나리오 목록과 참고 사항

시나리오 목록은 실행 파일과 같은 폴더의 `scenario.txt`에서 읽습니다. 목록을 열 때마다 다시 읽습니다.

    표시 이름1|시나리오1
    PC에 MTP로 연결|단말을 MTP(파일 전송) 모드로 PC에 연결

알아둘 점:

* 로그 원문은 AI가 고른 줄 번호로 glogg가 파일에서 직접 가져오므로 바뀌거나 생략되지 않습니다. 단계 선택과 설명은 AI가 하므로 확인이 필요합니다.
* 다이어그램에는 드라이버, USB HAL, USB Framework 레인이 항상 함께 나옵니다. 로그가 없는 레인은 `(로그 없음)`으로 표시합니다.
  다른 모듈의 로그로 AI가 추정한 레인은 `(로그 없음, 추정)`으로 표시합니다.
* dumpState의 logcat은 보통 1~2시간만 남습니다. dumpState와 같은 폴더에 `sfslog.0`, `sfslog.1`(`.gz` 그대로도 가능)이 있으면
  자동으로 함께 사용하여 더 오래된 프레임워크 로그까지 분석합니다.
* 커널 시각은 양쪽 로그에 모두 남은 USB 이벤트 등을 기준으로 logcat 시각으로 환산하고 `≈`를 붙입니다. 기준점이 없는 구간은 커널 시각을 `[초]` 그대로 표시합니다.
* USB 관련 줄만 추려 외부 AI 서비스로 보냅니다. 너무 길면(30만 자) 일부를 빼고 보내며, 뺀 줄 수를 결과 창에 표시합니다.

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

## 진행 상황 (2026-12-26 기준)

원본 glogg에 추가하거나 고친 내용입니다. 아직 커밋하지 않은 작업 상태입니다.

| 항목 | 상태 | 주요 소스 |
|---|---|---|
| 이름과 설정 저장 위치를 custom_glogg로 변경 | 완료 | `glogg.pro`, `src/main.cpp`, `src/persistentinfo.cpp` |
| `build.sh`로 Linux / Windows 빌드 | 완료 | `build.sh`, `docker/` |
| 버그 수정 (아래 목록) | 완료 | `src/data/`, `src/mainwindow.cpp` |
| CP949/EUC-KR 인코딩 | 완료 | `src/data/logdata.cpp`, `src/mainwindow.cpp` |
| AI 패널 (Claude Code / Codex, 모델 선택, 감지) | 완료, Codex 실행은 미확인 | `src/aipanel.*`, `src/aicli.*` |
| USB 로그 추출, 커널 시각 환산, `sfslog` 자동 사용 | 완료 | `src/usblogextractor.*`, `src/logclock.*`, `src/gzip.*` |
| 시나리오 목록과 USB 시나리오 분석 | 완료 | `src/scenariolist.*`, `src/usbanalysis.*` |
| 시퀀스 다이어그램, 로그 단계 리포트 | 완료 | `src/sequencediagram.*`, `src/analysisreport.*`, `src/analysisview.*` |
| 반복 구간 찾기 | 완료 | `src/repetition.*` |
| 로그에서 시퀀스 역추적, 예상 시나리오 | 완료 | `src/usbanalysis.*`, `src/aipanel.*` |

수정한 버그:

* 줄 위치 인덱스가 바뀐 뒤에도 해제되거나 이동한 메모리를 캐시가 가리키던 문제
* 인덱스 블록을 줄인 뒤 옛 주소로 위치를 계산하던 문제
* 줄바꿈 없이 끝난 파일이 4GB 경계를 넘어 커질 때 줄 위치가 틀어지던 문제
* 파일을 다시 읽거나 파일이 잘리는 순간 없는 줄의 위치를 읽던 문제
* 파일을 열지 않은 상태에서 `Encoding` 메뉴를 고르면 종료되던 문제

확인한 것:

* 단위 테스트 64개 통과, Linux와 Windows 빌드 성공
* 실제 dumpState와 `sfslog`로 Claude Code 분석을 실행하여 리포트의 로그가 원본과 같은지 비교

아직 확인하지 못한 것과 한계:

* Windows 실행 파일은 빌드만 확인했고 실행해 보지 않음
* Codex는 로그인이 만료되어 실제 분석을 실행해 보지 않음
* `USB 연결 끊김/재연결` 반복은 해당하는 실제 로그가 없어 단위 테스트로만 확인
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

The tests are built using CMake, and require Qt5 and the Google Mocks source.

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
