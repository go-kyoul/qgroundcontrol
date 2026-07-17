# Custom QGC Android UVC 수정·빌드 절차서

## 1. 목적과 적용 범위

이 문서는 현재 완성된 Custom QGC를 이후에 수정하고 Android ARM64 Debug APK로
다시 빌드할 때 사용하는 운영 절차서다.

다음 작업을 다룬다.

1. 현재 성공한 빌드 환경 복원
2. C++, QML, Java, Gradle 및 Android 설정 수정
3. 증분 CMake/Ninja/Gradle 빌드
4. APK 서명과 실제 패키지 ID 검사
5. 휴대폰 설치 및 USB UVC 카메라 시험
6. 자주 발생한 오류의 원인과 복구 방법

최초 환경 구축 과정과 시행착오의 상세 기록은
`QGC_Android_build_handoff.md`를 참고한다.

---

## 2. 현재 검증된 기준 상태

2026-07-17 기준 다음 결과를 실제로 확인했다.

```text
Git branch:             codex/android-usb-uvc
Application name:       QGCUVC
Java namespace:         org.mavlink.qgroundcontrol
Android applicationId:  com.gododynamics.qgcuvc
Compile/target SDK:      36
Minimum SDK:             28
NDK:                     r27c (27.2.12479018)
Native ABI:              arm64-v8a
Qt:                      6.11.1
Build type:              Debug
APK signing:             성공
휴대폰 APK 설치:         성공
USB UVC 카메라 연결:     성공
```

검증된 APK:

```text
C:\QGC-Build\Android-debug\android-build\QGCUVC.apk
```

검증된 APK 메타데이터:

```text
package: name='com.gododynamics.qgcuvc'
application-label:'QGCUVC'
sdkVersion:'28'
targetSdkVersion:'36'
native-code: 'arm64-v8a'
```

---

## 3. 고정 경로와 도구 버전

모든 명령은 일반 Windows PowerShell에서 실행한다.

```powershell
$qgcSrc      = "C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl"
$qgcBuild    = "C:\QGC-Build\Android-debug"
$androidSdk  = "$env:LOCALAPPDATA\Android\Sdk"
$androidNdk  = "$androidSdk\ndk\27.2.12479018"
$qtTarget    = "C:\Qt\6.11.1\android_arm64_v8a"
$qtHost      = "C:\Qt\6.11.1\msvc2022_64"
$javaHome    = "C:\Program Files\Android\Android Studio\jbr"
$pythonExe   = "$qgcSrc\.venv\Scripts\python.exe"
$qgcKeystore = "$env:USERPROFILE\.android\qgc-debug.keystore"
```

경로 확인:

```powershell
$requiredPaths = @(
    $qgcSrc,
    $qgcBuild,
    "$androidSdk\platforms\android-36\android.jar",
    "$androidSdk\build-tools\36.0.0\aapt2.exe",
    "$androidNdk\build\cmake\android.toolchain.cmake",
    "$qtTarget\lib\cmake\Qt6\qt.toolchain.cmake",
    "$qtHost\bin\androiddeployqt.exe",
    "$javaHome\bin\java.exe",
    $pythonExe,
    $qgcKeystore
)

$requiredPaths | ForEach-Object {
    [PSCustomObject]@{ Path = $_; Exists = Test-Path -LiteralPath $_ }
}
```

하나라도 `Exists=False`이면 빌드를 시작하기 전에 해당 설치 또는 경로를 확인한다.

---

## 4. Android API 값의 의미

세 값은 서로 다른 역할을 한다.

```text
compileSdk / targetSdk = 36
minSdk                 = 28
ANDROID_PLATFORM       = android-28
```

- API 36은 Java/Kotlin 컴파일 및 앱의 Android target SDK다.
- API 28은 앱이 지원하는 최소 Android 버전이다.
- CMake의 `ANDROID_PLATFORM=android-28`은 NDK C/C++ 코드의 최소 실행 API다.
- NDK r27c를 사용하면서 API 36을 target으로 하는 APK를 만들 수 있다.

`ANDROID_PLATFORM=android-36`으로 바꾸지 않는다.

---

## 5. PowerShell 빌드 환경 준비

새 PowerShell 창을 열 때마다 다음을 실행한다.

```powershell
$qgcSrc      = "C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl"
$qgcBuild    = "C:\QGC-Build\Android-debug"
$androidSdk  = "$env:LOCALAPPDATA\Android\Sdk"
$androidNdk  = "$androidSdk\ndk\27.2.12479018"
$qtTarget    = "C:\Qt\6.11.1\android_arm64_v8a"
$qtHost      = "C:\Qt\6.11.1\msvc2022_64"
$javaHome    = "C:\Program Files\Android\Android Studio\jbr"
$pythonExe   = "$qgcSrc\.venv\Scripts\python.exe"
$qgcKeystore = "$env:USERPROFILE\.android\qgc-debug.keystore"

$env:ANDROID_SDK_ROOT = $androidSdk
$env:ANDROID_HOME     = $androidSdk
$env:ANDROID_NDK      = $androidNdk
$env:ANDROID_NDK_ROOT = $androidNdk
$env:ANDROID_PLATFORM = "android-28"

$env:QT_ROOT_DIR  = $qtTarget
$env:QT_HOST_PATH = $qtHost
$env:JAVA_HOME    = $javaHome

$env:QT_ANDROID_KEYSTORE_PATH       = $qgcKeystore
$env:QT_ANDROID_KEYSTORE_ALIAS      = "androiddebugkey"
$env:QT_ANDROID_KEYSTORE_STORE_PASS = "android"
$env:QT_ANDROID_KEYSTORE_KEY_PASS   = "android"

$env:GRADLE_OPTS = "-Dorg.gradle.daemon=false"
$env:PATH = "$javaHome\bin;$androidSdk\platform-tools;$env:PATH"

$caBundle = (& $pythonExe -c "import certifi; print(certifi.where())").Trim()
```

기본 확인:

```powershell
cmake --version
ninja --version
& "$javaHome\bin\java.exe" -version
& "$androidNdk\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe" --version
& $pythonExe --version
Test-Path -LiteralPath $caBundle
```

Codex 셸에서 NDK Clang이 `Permission denied`를 내더라도 일반 PowerShell에서 위
명령이 성공하면 NDK를 재설치하지 않는다. 실제 Android 빌드는 일반 PowerShell에서
진행한다.

---

## 6. 앱 ID와 Java namespace 유지 규칙

현재 [android/build.gradle](android/build.gradle)의 핵심 설정은 다음과 같다.

```groovy
android {
    namespace 'org.mavlink.qgroundcontrol'

    defaultConfig {
        applicationId "com.gododynamics.qgcuvc"
    }
}
```

두 값은 합치거나 함께 변경하지 않는다.

```text
namespace     = Java 코드, R 클래스, BuildConfig가 속하는 패키지
applicationId = Android가 설치 앱을 구분하는 최종 APK ID
```

Java 파일은 계속 다음 package를 사용한다.

```java
package org.mavlink.qgroundcontrol;
```

따라서 `QGCLogger.java`에서는 같은 namespace의 `BuildConfig.DEBUG`를 직접 사용한다.
다음 import를 추가하면 안 된다.

```java
import com.gododynamics.qgcuvc.BuildConfig;
```

브랜드 또는 패키지 ID를 다시 변경할 경우 아래 세 곳을 같은 값으로 맞춘다.

1. `android/build.gradle`의 `applicationId`
2. CMake의 `QGC_PACKAGE_NAME`
3. CMake의 `QGC_ANDROID_PACKAGE_NAME`

Java namespace는 `org.mavlink.qgroundcontrol`로 유지한다.

---

## 7. UVC 구현 구조와 주요 수정 파일

현재 데이터 흐름은 다음과 같다.

```text
USB UVC 카메라
  → Android UsbManager 및 USB 권한
  → UVCAndroid 1.0.13 / libuvc
  → RGBX 프레임 콜백
  → JNI
  → QVideoFrame(Format_RGBA8888)
  → QVideoSink
  → QGC Fly View
```

주요 파일:

| 역할 | 파일 |
|---|---|
| UVCAndroid 의존성, namespace, applicationId | `android/build.gradle` |
| Android USB 연결·권한·프레임 콜백 | `android/src/org/mavlink/qgroundcontrol/QGCUvcCamera.java` |
| JNI와 QVideoFrame 변환 | `src/VideoManager/VideoReceiver/QtMultimedia/AndroidUvcCamera.cc/.h` |
| QGC UVC 소스 열거와 선택 | `src/VideoManager/VideoReceiver/QtMultimedia/UVCReceiver.cc/.h` |
| Android C++ 소스 등록 | `src/VideoManager/VideoReceiver/QtMultimedia/CMakeLists.txt` |
| JNI native method 등록 | `src/Android/AndroidInit.cc` |
| 영상 소스 상태 연결 | `src/VideoManager/VideoManager.cc/.h` |
| UVC 설정 항목 | `src/Settings/VideoSettings.cc/.h` |
| Fly View의 QVideoSink 연결 | `src/FlyView/FlightDisplayViewUVC.qml` |
| USB intent와 Android 권한 | `android/AndroidManifest.xml` |

현재 Java 계층은 UVCAndroid에 `PIXEL_FORMAT_RGBX` 프레임을 요청한다. MJPEG 또는
YUY2 입력은 UVC 계층에서 처리된 뒤 RGBX로 C++에 전달된다. 현재 구현을 H.264 UVC
스트림 지원으로 간주하면 안 된다. H.264 전용 카메라는 별도 MediaCodec 또는 지원
백엔드가 필요하다.

---

## 8. 수정 전 확인

작업을 시작하기 전에 현재 브랜치와 변경 파일을 확인한다.

```powershell
git -C $qgcSrc branch --show-current
git -C $qgcSrc status --short
git -C $qgcSrc diff --stat
```

현재 작업 트리는 UVC 구현 파일이 아직 수정·미추적 상태일 수 있다. 기존 변경을
삭제하거나 초기화하지 않는다. 특히 다음 파일은 빌드 산출물 또는 개인 파일이므로
소스 커밋에 넣지 않는다.

```text
debug.keystore
android/build.gradle.bak2
*.apk
android-build/
.ninja_deps
```

수정 후 최소 정적 확인:

```powershell
git -C $qgcSrc diff --check
git -C $qgcSrc diff --stat
git -C $qgcSrc status --short
```

`LF will be replaced by CRLF`는 줄바꿈 경고다. `diff --check`가 실제 오류를 출력하지
않으면 소스 문법 오류와는 별개다.

---

## 9. 변경 종류별 빌드 방식

| 변경 내용 | 필요한 작업 |
|---|---|
| C++, 헤더, QML 수정 | 바로 증분 빌드 |
| Java UVC 코드 수정 | 증분 빌드. 반영이 의심되면 `android-build`만 재생성 |
| CMakeLists 또는 CMake 옵션 수정 | CMake 재구성 후 빌드 |
| `build.gradle`, Manifest, Maven 의존성 수정 | `android-build` 삭제 후 재구성·빌드 권장 |
| 앱 이름 또는 applicationId 수정 | CMake 캐시와 Gradle 값을 맞추고 `android-build` 재생성 필수 |
| 긴 경로가 Ninja에 남음 | `.ninja_deps`만 제거한 뒤 재구성·빌드 |

전체 `C:\QGC-Build\Android-debug` 디렉터리를 매번 삭제하지 않는다. 대부분의 수정은
기존 C++ 오브젝트를 유지한 증분 빌드로 처리할 수 있다.

---

## 10. CMake 재구성

일반적인 C++/QML 수정만 했다면 이 단계를 생략하고 바로 11절로 진행해도 된다.
CMake, Gradle, 패키지 설정을 수정했거나 구성 상태가 의심될 때 실행한다.

```powershell
cmake -S $qgcSrc -B $qgcBuild -G Ninja `
    "-DCMAKE_TOOLCHAIN_FILE=$qtTarget\lib\cmake\Qt6\qt.toolchain.cmake" `
    "-DQT_CHAINLOAD_TOOLCHAIN_FILE=$androidNdk\build\cmake\android.toolchain.cmake" `
    "-DCMAKE_PREFIX_PATH=$qtTarget" `
    "-DQT_HOST_PATH=$qtHost" `
    "-DANDROID_NDK=$androidNdk" `
    "-DANDROID_PLATFORM=android-28" `
    "-DANDROID_ABI=arm64-v8a" `
    "-DCMAKE_BUILD_TYPE=Debug" `
    "-DPython3_EXECUTABLE=$pythonExe" `
    "-DPython_EXECUTABLE=$pythonExe" `
    "-DQGC_AUTO_PYTHON_VENV=OFF" `
    "-DQGC_USE_CACHE=OFF" `
    "-DQGC_BUILD_TESTING=OFF" `
    "-DQT_ANDROID_SIGN_APK=ON" `
    "-DQGC_PACKAGE_NAME=com.gododynamics.qgcuvc" `
    "-DQGC_ANDROID_PACKAGE_NAME=com.gododynamics.qgcuvc" `
    "-DQGC_APP_NAME=QGCUVC" `
    "-DCMAKE_TLS_CAINFO=$caBundle"
```

성공 기준:

```text
Configuring done
Generating done
Build files have been written to: C:/QGC-Build/Android-debug
```

CMake 캐시 확인:

```powershell
Select-String -LiteralPath "$qgcBuild\CMakeCache.txt" `
    -Pattern '^QGC_PACKAGE_NAME:|^QGC_ANDROID_PACKAGE_NAME:|^QGC_APP_NAME:|^ANDROID_PLATFORM:|^CMAKE_BUILD_TYPE:'
```

필수 결과:

```text
ANDROID_PLATFORM:UNINITIALIZED=android-28
CMAKE_BUILD_TYPE:STRING=Debug
QGC_ANDROID_PACKAGE_NAME:STRING=com.gododynamics.qgcuvc
QGC_APP_NAME:STRING=QGCUVC
QGC_PACKAGE_NAME:STRING=com.gododynamics.qgcuvc
```

---

## 11. 증분 빌드

```powershell
cmake --build $qgcBuild --parallel 4 2>&1 |
    Tee-Object "$qgcBuild\qgc-build.log"
```

메모리 또는 CPU 사용량이 높으면 다음처럼 낮춘다.

```powershell
cmake --build $qgcBuild --parallel 2 2>&1 |
    Tee-Object "$qgcBuild\qgc-build.log"
```

성공 기준:

```text
BUILD SUCCESSFUL
```

오류를 빠르게 찾는 명령:

```powershell
Select-String -LiteralPath "$qgcBuild\qgc-build.log" `
    -Pattern 'FAILED:|error:|FAILURE:|BUILD FAILED' `
    -Context 3,8
```

---

## 12. Android 패키징 결과만 새로 만들기

Gradle, Manifest, Java 패키징, 앱 이름 또는 applicationId를 수정한 경우 사용한다.
소스나 C++ 오브젝트는 삭제하지 않는다.

먼저 대상 경로가 정확한지 확인한다.

```powershell
if ($qgcBuild -ne "C:\QGC-Build\Android-debug") {
    throw "Unexpected build path: $qgcBuild"
}
```

그다음 생성된 Android 패키징 폴더만 제거하고 다시 빌드한다.

```powershell
Remove-Item -LiteralPath "$qgcBuild\android-build" `
    -Recurse -Force -ErrorAction SilentlyContinue

cmake -S $qgcSrc -B $qgcBuild
cmake --build $qgcBuild --parallel 4 2>&1 |
    Tee-Object "$qgcBuild\qgc-build.log"
```

---

## 13. APK 위치와 필수 검사

APK 검색:

```powershell
Get-ChildItem -LiteralPath $qgcBuild -Recurse -Filter '*.apk' -File |
    Select-Object FullName, Length, LastWriteTime
```

현재 대표 APK:

```powershell
$apkPath = "$qgcBuild\android-build\QGCUVC.apk"
Test-Path -LiteralPath $apkPath
Get-Item -LiteralPath $apkPath | Select-Object FullName,Length,LastWriteTime
```

실제 패키지 ID 검사:

```powershell
& "$androidSdk\build-tools\36.0.0\aapt2.exe" dump badging $apkPath |
    Select-String 'package:|application-label:|sdkVersion:|targetSdkVersion:|native-code:'
```

반드시 다음 값이 나와야 한다.

```text
package: name='com.gododynamics.qgcuvc'
application-label:'QGCUVC'
sdkVersion:'28'
targetSdkVersion:'36'
native-code: 'arm64-v8a'
```

APK 서명 검사:

```powershell
& "$androidSdk\build-tools\36.0.0\apksigner.bat" `
    verify --verbose --print-certs $apkPath
```

현재 Debug APK는 `Verifies` 및 `Verified using v3 scheme: true`가 정상 기준이다.
최소 SDK가 28이므로 v1/v2가 false인 것은 현재 설치 실패의 원인이 아니다.

---

## 14. 휴대폰 설치

USB 디버깅과 ADB를 사용할 경우:

```powershell
adb devices
adb install -r $apkPath
adb shell pm list packages | Select-String 'com.gododynamics.qgcuvc'
```

첫 설치라면 파일을 휴대폰에 복사해 Android 파일 관리자에서 설치해도 된다.
공식 QGC의 ID는 `org.mavlink.qgroundcontrol`, Custom QGC의 ID는
`com.gododynamics.qgcuvc`이므로 두 앱을 동시에 설치할 수 있다.

`INSTALL_FAILED_UPDATE_INCOMPATIBLE`가 발생하면 먼저 APK의 실제 package ID를
13절의 `aapt2`로 검사한다. Custom QGC가 이미 설치돼 있지만 서명 키가 바뀐 경우에만
마지막 수단으로 아래 명령을 사용한다.

```powershell
adb uninstall com.gododynamics.qgcuvc
adb install $apkPath
```

`adb uninstall`은 Custom QGC의 앱 설정과 저장 데이터를 삭제한다.

---

## 15. USB UVC 실기기 시험

권장 시험 순서:

1. QGCUVC를 실행한다.
2. USB UVC 카메라를 휴대폰에 연결한다.
3. Android USB 장치 권한 요청을 허용한다.
4. QGC의 Video Source에서 `USB UVC: ...` 항목을 선택한다.
5. Fly View에 영상이 표시되는지 확인한다.
6. 카메라를 분리했다가 다시 연결하여 장치 목록과 영상이 복구되는지 확인한다.
7. 앱을 완전히 종료한 뒤 다시 실행하여 재연결을 확인한다.

Logcat 초기화 및 확인:

```powershell
adb logcat -c
adb logcat |
    Select-String 'QGCUvcCamera|AndroidUvcCamera|UVCReceiver|USB UVC|VideoManager'
```

확인할 항목:

- USB 장치 열거
- USB 권한 승인 또는 거부
- 카메라 open/close/disconnect
- 선택된 프리뷰 크기
- JNI 프레임 콜백 오류
- `QVideoSink`에 전달할 수 없는 잘못된 프레임

---

## 16. 오류별 복구 절차

### 16.1 앱 이름만 바뀌고 설치가 안 됨

증상:

```text
application-label:'QGCUVC'
package: name='org.mavlink.qgroundcontrol'
```

원인:

- APK의 `applicationId`가 공식 QGC와 같다.
- Android가 별도 앱이 아니라 기존 공식 QGC의 업데이트로 판단한다.
- 공식 QGC와 Debug APK의 서명 키가 달라 설치를 거부한다.

해결:

1. `android/build.gradle`의 namespace는 `org.mavlink.qgroundcontrol`로 유지한다.
2. `defaultConfig`에 `applicationId "com.gododynamics.qgcuvc"`를 지정한다.
3. CMake의 두 package 옵션을 같은 값으로 설정한다.
4. `android-build`을 재생성한다.
5. `aapt2 dump badging`으로 실제 package를 검사한다.

### 16.2 QGCLogger에서 BuildConfig를 찾지 못함

증상:

```text
cannot find symbol BuildConfig
```

원인:

- Java namespace를 applicationId와 함께 변경했거나 잘못된 `BuildConfig` import를
  추가했다.

해결:

```groovy
namespace 'org.mavlink.qgroundcontrol'
applicationId "com.gododynamics.qgcuvc"
```

`QGCLogger.java`에서 `com.gododynamics.qgcuvc.BuildConfig` import를 제거한다.

### 16.3 C++의 사용하지 않는 JNI 매개변수 오류

증상:

```text
error: unused parameter 'env' [-Werror,-Wunused-parameter]
```

QGC는 `-Werror`를 사용하므로 경고도 빌드 실패가 된다. 사용하지 않는 매개변수의
이름을 제거한다.

```cpp
void nativeCameraError(JNIEnv *, jclass, jlong callbackId, jstring message)
```

### 16.4 Windows 260자 긴 경로 오류

증상:

```text
ninja: error: Stat(.../android/.gradle-uvc-check/...):
Filename longer than 260 characters
```

원인:

- 소스 경로 아래 임시 Gradle 캐시가 깊은 Maven 경로를 만들었다.
- 폴더 삭제 후에도 Ninja의 `.ninja_deps`가 오래된 파일을 기억할 수 있다.

아래 명령은 정확히 지정된 임시 폴더와 Ninja 의존성 DB만 제거한다.

```powershell
if ($qgcSrc -ne "C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl") {
    throw "Unexpected source path: $qgcSrc"
}
if ($qgcBuild -ne "C:\QGC-Build\Android-debug") {
    throw "Unexpected build path: $qgcBuild"
}

Remove-Item -LiteralPath "$qgcSrc\android\.gradle-uvc-check" `
    -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath "$qgcBuild\.ninja_deps" `
    -Force -ErrorAction SilentlyContinue

cmake -S $qgcSrc -B $qgcBuild
cmake --build $qgcBuild --parallel 4
```

전체 소스나 전체 빌드 디렉터리를 삭제할 필요는 없다.

### 16.5 API 36과 ANDROID_PLATFORM 혼동

다음 조합을 유지한다.

```text
compile/target SDK = 36
min SDK            = 28
ANDROID_PLATFORM   = android-28
NDK                = r27c
```

### 16.6 USB 카메라는 연결되지만 영상이 보이지 않음

다음 순서로 확인한다.

1. Video Source가 `USB UVC: ...`인지 확인한다.
2. USB 권한 요청을 허용했는지 확인한다.
3. Logcat에서 `QGCUvcCamera`, `AndroidUvcCamera`, `UVCReceiver` 오류를 찾는다.
4. Java 콜백의 프리뷰 크기와 RGBX 프레임 크기를 확인한다.
5. `FlightDisplayViewUVC.qml`의 `videoSink: videoOutput.videoSink` 연결을 확인한다.
6. 카메라가 H.264 전용 출력만 제공하는지 확인한다.

---

## 17. 수정 후 완료 체크리스트

### 소스 확인

- [ ] 의도한 파일만 수정했는가
- [ ] `git diff --check`가 실제 오류 없이 끝났는가
- [ ] `debug.keystore`, 백업 파일, APK를 커밋 대상에서 제외했는가
- [ ] Java namespace와 applicationId 역할을 혼동하지 않았는가

### 빌드 확인

- [ ] CMake configure가 성공했는가
- [ ] `ANDROID_PLATFORM=android-28`인가
- [ ] `cmake --build`가 `BUILD SUCCESSFUL`로 끝났는가
- [ ] 빌드 로그에 `FAILED`, `error`, `BUILD FAILED`가 없는가

### APK 확인

- [ ] APK가 `android-build\QGCUVC.apk`에 생성됐는가
- [ ] package가 `com.gododynamics.qgcuvc`인가
- [ ] label이 `QGCUVC`인가
- [ ] min SDK 28 / target SDK 36인가
- [ ] ABI가 arm64-v8a인가
- [ ] `apksigner verify`가 성공하는가

### 실기기 확인

- [ ] 공식 QGC와 Custom QGC가 동시에 설치되는가
- [ ] USB UVC 카메라가 목록에 나타나는가
- [ ] USB 권한 요청과 승인이 정상인가
- [ ] Fly View에 영상이 표시되는가
- [ ] USB 분리·재연결이 정상인가
- [ ] 앱 재시작 후 다시 연결되는가

---

## 18. 가장 짧은 반복 빌드 절차

환경이 이미 구성돼 있고 C++ 또는 QML만 수정한 경우에는 다음 순서면 충분하다.

```powershell
$qgcSrc   = "C:\Users\kyoul\OneDrive\Documents\CustomQGC\QGroundControl"
$qgcBuild = "C:\QGC-Build\Android-debug"
$androidSdk = "$env:LOCALAPPDATA\Android\Sdk"

git -C $qgcSrc diff --check

cmake --build $qgcBuild --parallel 4 2>&1 |
    Tee-Object "$qgcBuild\qgc-build.log"

$apkPath = "$qgcBuild\android-build\QGCUVC.apk"

& "$androidSdk\build-tools\36.0.0\aapt2.exe" dump badging $apkPath |
    Select-String 'package:|application-label:|sdkVersion:|targetSdkVersion:|native-code:'

& "$androidSdk\build-tools\36.0.0\apksigner.bat" verify --verbose $apkPath

adb install -r $apkPath
```

Gradle, Manifest, applicationId 또는 Android Java 패키징을 수정했다면 먼저 12절에
따라 `android-build`을 재생성한다.
