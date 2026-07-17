# QGroundControl Android 빌드 인수인계 문서

## 1. 작업 목적

Windows 환경에서 QGroundControl(QGC) 소스를 Android ARM64용 Debug APK로 빌드한다.

최종 목적은 다음과 같다.

1. QGC Android APK 빌드 환경 구성
2. 서명된 Debug APK 생성
3. 공식 QGC와 동시에 설치할 수 있도록 패키지명 분리
4. Android에서 USB UVC 카메라 입력을 연결할 수 있도록 QGC 수정 및 로그 확인
5. 필요 시 `QMediaDevices::videoInputs()` 열거 결과를 Logcat으로 확인

이 문서는 **커스텀 패키지 ID를 가진 Debug APK 빌드와 APK 검사까지 완료된 상태**를 기준으로 작성되었다.

---

## 2. 현재 상태 요약

현재까지 완료된 항목:

- Android SDK 설치 확인
- Android Platform API 36 설치 확인
- Android Build Tools 36.0.0 설치 확인
- Android NDK r27c 설치 확인
- NDK Clang 18.0.3 직접 실행 확인
- Java 21 환경 확인
- Qt 6.11.1 Android ARM64 키트 설치 확인
- Qt 6.11.1 MSVC 2022 64-bit 호스트 키트 설치 확인
- Python 3.11.9 가상환경 확인
- QGC Python generator 의존성 설치
- `tomli` 검사 오류 우회
- Debug keystore 생성
- Qt Android toolchain 및 NDK chainload 구성 성공
- CMake Android configure 성공
- OpenSSL 다운로드 TLS 인증서 문제 해결
- 빌드 디렉터리를 OneDrive 밖으로 분리

현재 빌드 상태:

- Java namespace와 Android 설치용 패키지 ID 분리 완료
- 앱 표시 이름을 `QGCUVC`로 변경 완료
- `cmake --build`로 서명된 Debug APK 생성 완료
- `aapt2`로 최종 APK의 패키지 ID, SDK, ABI 검사 완료
- APK를 휴대폰에 설치하고 USB UVC 카메라 연결 성공
- 남은 권장 시험: Fly View 영상 표시, USB 분리·재연결, 앱 재시작 후 재연결

현재 확정된 Android 식별값:

```text
Java namespace:        org.mavlink.qgroundcontrol
Android applicationId: com.gododynamics.qgcuvc
표시 이름:             QGCUVC
```

---

## 3. 소스 및 빌드 경로

```powershell
$src   = "C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl"
$build = "C:\QGC-Build\Android-debug"
```

소스는 OneDrive 안에 있지만, 빌드 디렉터리는 OneDrive 밖에 둔다.

이유:

- OneDrive 동기화로 인한 파일 잠금 방지
- 대량의 중간 빌드 파일 동기화 방지
- Ninja 및 CMake 파일 생성 성능 저하 방지

---

## 4. 설치된 툴체인

### Android SDK

```text
C:\Users\kyoul\AppData\Local\Android\Sdk
```

확인된 구성:

```text
Platform API: 36
Build Tools: 36.0.0
NDK: 27.2.12479018 (r27c)
Platform Tools: 설치됨
```

확인된 파일:

```text
C:\Users\kyoul\AppData\Local\Android\Sdk\platforms\android-36\android.jar
C:\Users\kyoul\AppData\Local\Android\Sdk\build-tools\36.0.0\aapt2.exe
C:\Users\kyoul\AppData\Local\Android\Sdk\ndk\27.2.12479018\build\cmake\android.toolchain.cmake
```

### Android NDK Clang

실행 파일:

```text
C:\Users\kyoul\AppData\Local\Android\Sdk\ndk\27.2.12479018\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe
```

확인 결과:

```text
Android clang version 18.0.3
Target: x86_64-w64-windows-gnu
```

Clang 직접 실행은 일반 PowerShell에서 정상 동작한다.

### Java

```text
C:\Program Files\Android\Android Studio\jbr
```

QGC 빌드 설정상 Java 21을 사용한다.

### Qt

타깃 Android Qt:

```text
C:\Qt\6.11.1\android_arm64_v8a
```

호스트 Windows Qt:

```text
C:\Qt\6.11.1\msvc2022_64
```

확인된 파일:

```text
C:\Qt\6.11.1\android_arm64_v8a\lib\cmake\Qt6\qt.toolchain.cmake
C:\Qt\6.11.1\msvc2022_64\bin\androiddeployqt.exe
```

Qt Online Installer에서 선택한 주요 구성:

```text
Qt 6.11.1
- MSVC 2022 64-bit
- Android
- Qt Multimedia
- Qt Location
- Qt Positioning
- Qt Serial Port
- Qt Speech
- Qt Image Formats
- Qt Shader Tools
- Qt Connectivity
- Qt Graphs
- Qt Quick 3D
- Qt Sensors
- Qt State Machines
- Qt WebSockets
- Qt HTTP Server
```

`Qt SCXML`은 설치기에서 `Qt State Machines`로 표시된다.

---

## 5. QGC 빌드 설정 기준

QGC 저장소의 `.github/build-config.json` 기준:

```text
Qt: 6.11.1
Android Platform: 36
Android minimum SDK: 28
Build Tools: 36.0.0
NDK: r27c
NDK full version: 27.2.12479018
Java: 21
GStreamer Android: 1.28.4
```

중요한 구분:

```text
compileSdk / targetSdk = 36
minSdk = 28
NDK native platform = android-28
```

`ANDROID_PLATFORM=android-28`은 NDK C/C++ 바이너리의 최소 Android API를 의미한다.

이 값이 APK의 compile SDK를 28로 낮추는 것은 아니다.

---

## 6. 현재 PowerShell 환경 변수

PowerShell 창을 새로 열면 아래 설정을 다시 입력해야 한다.

```powershell
$src   = "C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl"
$build = "C:\QGC-Build\Android-debug"

$sdk      = "$env:LOCALAPPDATA\Android\Sdk"
$ndk      = "$sdk\ndk\27.2.12479018"
$qtTarget = "C:\Qt\6.11.1\android_arm64_v8a"
$qtHost   = "C:\Qt\6.11.1\msvc2022_64"
$java     = "C:\Program Files\Android\Android Studio\jbr"

$venvPython = "$src\.venv\Scripts\python.exe"

$env:ANDROID_SDK_ROOT = $sdk
$env:ANDROID_HOME     = $sdk
$env:ANDROID_NDK      = $ndk
$env:ANDROID_NDK_ROOT = $ndk
$env:ANDROID_PLATFORM = "android-28"

$env:QT_ROOT_DIR  = $qtTarget
$env:QT_HOST_PATH = $qtHost
$env:JAVA_HOME    = $java

$env:GRADLE_OPTS = "-Dorg.gradle.daemon=false"
$env:PATH = "$java\bin;$sdk\platform-tools;$env:PATH"
```

주의:

- `$env:`로 설정한 값은 현재 PowerShell 프로세스에만 적용된다.
- PowerShell을 닫으면 사라진다.
- Codex가 별도 셸을 열면 동일한 환경 변수를 다시 설정해야 한다.

---

## 7. Python 가상환경

가상환경 경로:

```text
C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl\.venv
```

Python 실행 파일:

```text
C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl\.venv\Scripts\python.exe
```

Python 버전:

```text
Python 3.11.9
```

설치된 generator 의존성:

```text
defusedxml
httpx
jinja2
tomli
```

설치 명령:

```powershell
& "$src\.venv\Scripts\python.exe" `
    "$src\tools\setup\install_python.py" scripts
```

추가 우회:

```powershell
& "$src\.venv\Scripts\python.exe" -m pip install --no-cache-dir --only-binary=:all: tomli
```

검사:

```powershell
& "$src\.venv\Scripts\python.exe" `
    "$src\tools\setup\install_python.py" scripts --check

$LASTEXITCODE
```

정상 결과:

```text
0
```

---

## 8. Python 관련 시행착오

Android 크로스컴파일 과정에서 QGC CMake가 다음 Linux식 경로를 찾았다.

```text
.venv/bin/python
```

Windows의 실제 경로는 다음이다.

```text
.venv/Scripts/python.exe
```

해결 방법:

```powershell
"-DPython3_EXECUTABLE=$venvPython"
"-DPython_EXECUTABLE=$venvPython"
"-DQGC_AUTO_PYTHON_VENV=OFF"
```

`tomli` 문제:

- Python 3.11에서는 `tomli`가 표준 라이브러리 `tomllib` 때문에 원래 필수가 아니다.
- QGC의 `--check` 로직이 환경 마커를 무시하고 `tomli` 패키지 존재만 검사했다.
- `pip install tomli`로 우회했다.

---

## 9. Debug APK 서명 설정

키스토어:

```text
C:\Users\kyoul\.android\qgc-debug.keystore
```

생성 명령:

```powershell
$keystoreDir = "$env:USERPROFILE\.android"
$keystore    = "$keystoreDir\qgc-debug.keystore"

New-Item -ItemType Directory `
    -Path $keystoreDir `
    -Force | Out-Null

if (!(Test-Path $keystore)) {
    & "$java\bin\keytool.exe" -genkeypair -v `
        -keystore $keystore `
        -storepass android `
        -alias androiddebugkey `
        -keypass android `
        -keyalg RSA `
        -keysize 2048 `
        -validity 10000 `
        -dname "CN=Android Debug,O=Android,C=US"
}
```

환경 변수:

```powershell
$env:QT_ANDROID_KEYSTORE_PATH       = $keystore
$env:QT_ANDROID_KEYSTORE_ALIAS      = "androiddebugkey"
$env:QT_ANDROID_KEYSTORE_STORE_PASS = "android"
$env:QT_ANDROID_KEYSTORE_KEY_PASS   = "android"
```

CMake 옵션:

```powershell
-DQT_ANDROID_SIGN_APK=ON
```

---

## 10. OpenSSL 다운로드 TLS 문제

CMake configure 중 다음 오류가 발생했다.

```text
SSL peer certificate or SSH remote key was not OK
```

대상 파일:

```text
android_openssl-b71f1470962019bd89534a2919f5925f93bc5779.zip
```

원인:

- CMake `file(DOWNLOAD)`가 GitHub HTTPS 인증서를 검증할 CA bundle을 제대로 찾지 못했다.

해결:

Python 가상환경의 `certifi` CA bundle을 사용했다.

```powershell
$ca = (& "$src\.venv\Scripts\python.exe" -c `
    "import certifi; print(certifi.where())").Trim()

Test-Path $ca
$ca
```

CMake configure 옵션:

```powershell
"-DCMAKE_TLS_CAINFO=$ca"
```

수동 다운로드 대안이 필요할 경우 QGC가 고정한 SHA-256은 다음이다.

```text
9277d62ecdb4809801e2c369e0a639c154e0d9137e8d60863b44bf07d16ed5b3
```

---

## 11. CMake configure 최종 명령

현재 구성에 사용한 핵심 명령은 다음과 같다.

```powershell
cmake -S $src -B $build -G Ninja `
    "-DCMAKE_TOOLCHAIN_FILE=$qtTarget\lib\cmake\Qt6\qt.toolchain.cmake" `
    "-DQT_CHAINLOAD_TOOLCHAIN_FILE=$ndk\build\cmake\android.toolchain.cmake" `
    "-DCMAKE_PREFIX_PATH=$qtTarget" `
    "-DQT_HOST_PATH=$qtHost" `
    "-DANDROID_NDK=$ndk" `
    "-DANDROID_PLATFORM=android-28" `
    "-DANDROID_ABI=arm64-v8a" `
    "-DCMAKE_BUILD_TYPE=Debug" `
    "-DPython3_EXECUTABLE=$venvPython" `
    "-DPython_EXECUTABLE=$venvPython" `
    "-DQGC_AUTO_PYTHON_VENV=OFF" `
    "-DQGC_USE_CACHE=OFF" `
    "-DQGC_BUILD_TESTING=OFF" `
    "-DQT_ANDROID_SIGN_APK=ON" `
    "-DQGC_PACKAGE_NAME=com.gododynamics.qgcuvc" `
    "-DQGC_ANDROID_PACKAGE_NAME=com.gododynamics.qgcuvc" `
    "-DQGC_APP_NAME=QGCUVC" `
    "-DCMAKE_TLS_CAINFO=$ca"
```

성공 기준:

```text
Configuring done
Generating done
Build files have been written to: C:/QGC-Build/Android-debug
```

---

## 12. 패키지 ID와 Java namespace 분리

공식 QGC 패키지명:

```text
org.mavlink.qgroundcontrol
```

처음 생성된 APK는 표시 이름만 `QGCUVC`이고 실제 패키지 ID는
`org.mavlink.qgroundcontrol`이었다. 공식 QGC가 이미 설치된 기기에서는 Android가
이를 업데이트로 취급한다. 공식 APK와 서명 키가 다르므로 설치는
`INSTALL_FAILED_UPDATE_INCOMPATIBLE`로 거부된다.

따라서 Android가 실제 설치 앱을 구분하는 `applicationId`를 명시해야 한다.

`android/build.gradle`의 현재 확정 구성:

```groovy
android {
    // Java 소스의 package 선언과 BuildConfig가 속하는 namespace
    namespace 'org.mavlink.qgroundcontrol'

    defaultConfig {
        // Android 기기에 설치되는 앱의 고유 ID
        applicationId "com.gododynamics.qgcuvc"
        resConfig "en"
        minSdkVersion qtMinSdkVersion
        targetSdkVersion qtTargetSdkVersion
    }
}
```

역할은 서로 다르다.

```text
namespace     = Java 코드, R 클래스, BuildConfig의 패키지
applicationId = APK 및 설치된 앱의 최종 식별자
```

Java 소스가 `package org.mavlink.qgroundcontrol;`를 계속 사용하므로 `namespace`는
변경하지 않는다. 그 결과 `QGCLogger.java`도 별도 import 없이 같은 namespace의
`BuildConfig.DEBUG`를 사용한다. `import com.gododynamics.qgcuvc.BuildConfig;`를
추가하면 안 된다.

`applicationId`를 다른 값으로 바꿀 때는 아래 CMake 값도 같은 값으로 맞춘 뒤,
생성된 Android 패키징 폴더를 다시 만들고 빌드한다.

권장값:

```text
com.gododynamics.qgcuvc
```

현재 앱 표시 이름:

```text
QGCUVC
```

이미 configure가 끝났다면 다음 명령으로 재구성할 수 있다.

```powershell
cmake -S $src -B $build `
    "-DQGC_PACKAGE_NAME=com.gododynamics.qgcuvc" `
    "-DQGC_ANDROID_PACKAGE_NAME=com.gododynamics.qgcuvc" `
    "-DQGC_APP_NAME=QGCUVC"
```

확인:

```powershell
Select-String `
    -Path "$build\CMakeCache.txt" `
    -Pattern "QGC_PACKAGE_NAME|QGC_ANDROID_PACKAGE_NAME|QGC_APP_NAME"
```

예상값:

```text
QGC_PACKAGE_NAME:STRING=com.gododynamics.qgcuvc
QGC_ANDROID_PACKAGE_NAME:STRING=com.gododynamics.qgcuvc
QGC_APP_NAME:STRING=QGCUVC
```

`applicationId`와 CMake 캐시 값을 변경한 경우에는 이전 Qt/Gradle 패키징 결과를
사용하지 않도록 아래를 먼저 실행한다. 이 작업은 C++ 오브젝트 파일을 지우지 않는다.

```powershell
Remove-Item -LiteralPath "$build\android-build" -Recurse -Force -ErrorAction SilentlyContinue
cmake --build $build --parallel 4
```

---

## 13. 실제 빌드 명령

```powershell
cmake --build $build --parallel 4 2>&1 |
    Tee-Object "$build\qgc-build.log"
```

리소스 부족 시:

```powershell
cmake --build $build --parallel 2 2>&1 |
    Tee-Object "$build\qgc-build.log"
```

주의:

- 첫 빌드는 시간이 오래 걸릴 수 있다.
- GStreamer, CPM 의존성, Gradle 의존성을 다운로드할 수 있다.
- Windows Defender 또는 백신이 빌드 도구를 검사해 지연될 수 있다.
- Gradle 데몬 종료 지연을 막기 위해 `GRADLE_OPTS=-Dorg.gradle.daemon=false`를 설정했다.

---

## 14. APK 검색

빌드 완료 후:

```powershell
Get-ChildItem $build -Recurse -Filter "*.apk" |
    Select-Object FullName, Length, LastWriteTime
```

예상 위치:

```text
C:\QGC-Build\Android-debug\android-build\*.apk
```

가장 최근 APK 선택:

```powershell
$apk = Get-ChildItem $build -Recurse -Filter "*.apk" |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1

$apk.FullName
```

### APK의 실제 식별값 검사

파일명이나 앱 표시 이름만으로 패키지 ID가 바뀌었는지 판단하면 안 된다. 반드시
`aapt2 dump badging` 결과를 확인한다.

```powershell
$apk = "$build\android-build\QGCUVC.apk"

& "$sdk\build-tools\36.0.0\aapt2.exe" dump badging $apk |
    Select-String "package:|application-label|sdkVersion|targetSdkVersion|native-code"
```

확정 빌드의 정상 결과:

```text
package: name='com.gododynamics.qgcuvc'
application-label:'QGCUVC'
sdkVersion:'28'
targetSdkVersion:'36'
native-code: 'arm64-v8a'
```

서명 검사:

```powershell
& "$sdk\build-tools\36.0.0\apksigner.bat" verify --verbose --print-certs $apk
```

Debug APK에서는 `Verified using v3 scheme: true`가 확인됐다. 최소 SDK가 28이므로
v1/v2가 false인 것은 설치 실패 원인이 아니다.

---

## 15. 휴대폰 설치 방법

ADB 없이도 설치 가능하다.

1. APK 파일을 휴대폰 `Download` 폴더로 복사
2. Android 파일 관리자에서 APK 실행
3. 해당 파일 관리자에 `알 수 없는 앱 설치` 권한 허용
4. 설치 진행

ADB 설치:

```powershell
adb devices
adb install -r $apk.FullName
```

실기기 확인 결과:

```text
QGCUVC APK 설치 성공
USB UVC 카메라 연결 성공
```

공식 QGC와 패키지명이 같고 서명키가 다르면 업데이트 설치가 실패한다. 현재 APK가
`com.gododynamics.qgcuvc`인지 위 검사로 확인한 뒤 설치한다.

예상 오류:

```text
INSTALL_FAILED_UPDATE_INCOMPATIBLE
```

그래서 커스텀 패키지명 사용을 권장한다.

---

## 16. 시행착오 정리

### 16.1 CMake preset 실패

문제:

```powershell
cmake --preset Android-debug
```

실패 원인:

- 로컬 클론에 루트 `CMakePresets.json`이 없거나 템플릿만 존재했다.

해결:

```powershell
cmake -S $src -B $build -G Ninja ...
```

형태로 직접 구성했다.

### 16.2 Git submodule 오류

문제:

```powershell
git submodule update --init --recursive
```

Windows Git 관련 오류가 발생했다.

판단:

- 현재 클론에는 빌드에 필요한 Git submodule 선언이 없었다.
- 주요 외부 의존성은 CPM 및 CMake 다운로드 스크립트가 처리한다.

### 16.3 Qt toolchain이 잘못된 NDK 경로 사용

초기에는 Qt Android 패키지가 `/opt/...` 형태의 잘못된 NDK 경로를 참조했다.

해결:

```powershell
"-DQT_CHAINLOAD_TOOLCHAIN_FILE=$ndk\build\cmake\android.toolchain.cmake"
"-DANDROID_NDK=$ndk"
"-DQT_HOST_PATH=$qtHost"
```

명시 후 NDK Clang 18.0.3을 정상 인식했다.

### 16.4 `ANDROID_PLATFORM=android-36` 실패

NDK r27c의 네이티브 플랫폼 범위와 맞지 않아 configure가 실패했다.

해결:

```powershell
-DANDROID_PLATFORM=android-28
```

QGC의 compile SDK와 target SDK는 별도로 API 36을 사용한다.

### 16.5 Codex 셸에서 Clang Permission denied

Codex 실행 중 NDK `clang.exe`에서 `Permission denied`가 발생했다.

일반 PowerShell에서 직접 실행:

```powershell
& $clang --version
```

결과는 정상.

판단:

- NDK 설치나 Windows ACL 문제가 아니라 Codex 세션 또는 해당 실행 환경 문제였다.
- 실제 빌드 명령은 일반 PowerShell에서 수행하는 것이 안정적이다.

### 16.6 Python 경로 문제

QGC가 Android 대상 빌드에서 Linux식 `.venv/bin/python`을 찾았다.

해결:

```powershell
-DPython3_EXECUTABLE=$venvPython
-DPython_EXECUTABLE=$venvPython
-DQGC_AUTO_PYTHON_VENV=OFF
```

### 16.7 `tomli` 검사 오류

Python 3.11에서는 설치 조건이 맞지 않아 `tomli`가 자동 설치되지 않았지만 QGC의 검사 로직이 누락으로 처리했다.

해결:

```powershell
& "$src\.venv\Scripts\python.exe" -m pip install --no-cache-dir --only-binary=:all: tomli
```

### 16.8 ccache 자동 감지

다음 ccache가 자동 감지됐다.

```text
C:\Strawberry\c\bin\ccache.exe
```

첫 빌드에서 변수를 줄이기 위해 비활성화했다.

```powershell
-DQGC_USE_CACHE=OFF
```

### 16.9 OpenSSL GitHub 다운로드 TLS 실패

해결:

```powershell
"-DCMAKE_TLS_CAINFO=$ca"
```

### 16.10 Gradle 임시 캐시의 Windows 긴 경로 오류

문제:

```text
ninja: error: Stat(.../android/.gradle-uvc-check/...): Filename longer than 260 characters
```

`android/.gradle-uvc-check`는 UVC 의존성 확인 중 생성된 임시 Gradle 캐시다. OneDrive
아래의 긴 소스 경로와 Gradle의 깊은 캐시 경로가 합쳐져 Windows의 260자 제한을 넘었다.
폴더 자체를 지운 뒤에도 Ninja의 내부 의존성 DB에 이전 파일 목록이 남아 있을 수 있다.

해결 순서:

```powershell
Remove-Item -LiteralPath "$src\android\.gradle-uvc-check" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath "$build\android-build" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath "$build\.ninja_deps" -Force -ErrorAction SilentlyContinue

cmake -S $src -B $build
cmake --build $build --parallel 4
```

`.ninja_deps`만 제거하는 것은 Ninja가 자동 생성하는 의존성 DB를 초기화하는 작업이다.
전체 C++ 빌드 디렉터리나 오브젝트 파일을 지울 필요는 없다.

---

## 17. 다음 작업 체크리스트

Codex는 다음 순서로 이어서 작업한다.

1. `android/build.gradle`의 `namespace`와 `applicationId` 확인
2. CMake 캐시의 `QGC_*PACKAGE_NAME` 및 `QGC_APP_NAME` 확인
3. 필요 시 CMake 재구성
4. `cmake --build` 실행
5. 오류 발생 시 `qgc-build.log` 분석
6. APK 위치 및 서명 확인
7. `aapt2 dump badging`으로 `com.gododynamics.qgcuvc` 확인
8. 공식 QGC와 QGCUVC의 휴대폰 병행 설치 완료
9. USB UVC 카메라 연결 완료
10. 권장 후속 시험: Fly View 영상 표시와 USB 분리·재연결 확인

---

## 18. UVC 카메라 시험 방향

### 실기기 확인 결과

2026-07-17 기준 다음을 확인했다.

```text
QGCUVC APK 설치 성공
USB UVC 카메라 연결 성공
```

다음 수동 시험을 권장한다.

1. Fly View에 실제 영상 프레임이 표시되는지 확인
2. USB 카메라를 분리한 뒤 다시 연결하여 자동 복구 확인
3. 앱을 종료·재시작한 뒤 권한 요청과 재연결 확인

### 초기 진단 시의 판단 기준

USB Camera 앱에서 카메라가 표시되는 것은 UVC 장치가 정상이라는 뜻이다.

하지만 해당 앱이 `UsbManager + libusb/libuvc`로 직접 접근할 수 있으므로, Qt의 `QMediaDevices::videoInputs()`에도 표시된다는 보장은 없다.

시험 순서:

1. QGC Android APK 빌드
2. USB 카메라 연결
3. QGC의 `Video Source` 목록 확인
4. 필요 시 `UVCReceiver.cc`에 `QMediaDevices::videoInputs()` 로그 추가
5. Logcat에서 카메라 목록 확인
6. Qt Camera2 계층에 표시되지 않으면 별도 Android USB Host UVC 백엔드 검토

가능한 두 경우:

```text
QMediaDevices::videoInputs()에 USB 카메라 표시
→ 기존 QGC UVCReceiver 경로 활용 가능

USB Camera 앱에서만 표시되고 Qt에서는 미표시
→ UsbManager + libuvc/JNI + QVideoSink 백엔드 필요
```

---

## 19. Codex에 전달할 실행 지시문

아래 문구를 그대로 사용할 수 있다.

```text
이 저장소는 Windows에서 QGroundControl Android ARM64 Debug APK 빌드 환경 구성이 완료된 상태다.

먼저 C:\QGC-Build\Android-debug\CMakeCache.txt와 생성된 빌드 파일을 확인하라.
환경 및 시행착오는 QGC_Android_build_handoff.md를 기준으로 한다.

현재 확정값은 다음과 같다.

QGC_PACKAGE_NAME=com.gododynamics.qgcuvc
QGC_ANDROID_PACKAGE_NAME=com.gododynamics.qgcuvc
QGC_APP_NAME=QGCUVC

`android/build.gradle`에서 namespace는 `org.mavlink.qgroundcontrol`로 유지하고,
applicationId는 `com.gododynamics.qgcuvc`인지 확인하라. 그다음 일반 PowerShell 환경에서 cmake --build를 실행하고,
모든 출력을 C:\QGC-Build\Android-debug\qgc-build.log에 저장하라.

Codex 환경에서 clang Permission denied가 재현되면 NDK를 재설치하지 말고,
일반 PowerShell에서 빌드하도록 안내하라.
NDK Clang 18.0.3은 이미 직접 실행 확인됐다.

빌드가 성공하면 APK의 정확한 경로와 크기를 보고하고, 서명 및
`aapt2 dump badging`의 실제 package ID를 확인하라.
휴대폰 설치와 UVC 카메라 연결은 이미 성공했다. 다음에는 Fly View 영상 표시와
USB 분리·재연결 동작을 확인하라.
```

---

## 20. 핵심 결론

현재 환경은 커스텀 패키지 ID의 Android Debug APK를 빌드하고 공식 QGC와 병행 설치할 수 있는 상태다.

완료된 핵심 요소:

```text
Android SDK/NDK 정상
Qt Android/host 키트 정상
Java 21 정상
Python venv 정상
Debug 서명키 정상
CMake Android configure 성공
TLS CA 문제 해결
`applicationId=com.gododynamics.qgcuvc` 적용
APK 빌드, 서명 및 실제 패키지 ID 검사 성공
휴대폰 APK 설치 성공
USB UVC 카메라 연결 성공
```

남은 핵심 작업:

```text
Fly View 영상 표시 확인
USB 분리·재연결 및 앱 재시작 후 재연결 확인
```
