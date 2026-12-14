param
(
    [string]$Sdk = $(if($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }),
    [string]$Ndk = $env:ANDROID_NDK_HOME
)

$ErrorActionPreference = 'Stop'
function Invoke-Tool
{
    $tool, $arguments = $args
    & $tool @arguments
    if($LASTEXITCODE) { throw "$tool failed with code $LASTEXITCODE" }
}

Push-Location (Join-Path $PSScriptRoot '..')
try
{
    if(!$Ndk)
    {
        $Ndk = (Get-ChildItem "$Sdk\ndk" -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
    }
    $compiler = "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe"
    $tools = (Get-ChildItem "$Sdk\build-tools" -Directory | Where-Object Name -match '^\d+\.\d+\.\d+$' |
              Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1).FullName
    $platform = (Get-ChildItem "$Sdk\platforms" -Directory | Where-Object Name -match '^android-\d+(\.\d+)?$' |
                 Sort-Object { [double]($_.Name -replace '^android-', '') } -Descending | Select-Object -First 1).FullName
    $api = "$platform\android.jar"
    if(!(Test-Path $compiler) -or !(Test-Path $api) -or !(Test-Path "$tools\aapt2.exe"))
    {
        throw 'Install Android SDK platform 35+, build tools 35+, NDK r28+ and JDK 17.'
    }

    $output = 'build\android'
    New-Item "$output\classes","$output\payload" -ItemType Directory -Force | Out-Null
    $targets = [ordered]@{'arm64-v8a'='aarch64'; 'x86_64'='x86_64'; 'armeabi-v7a'='armv7a'}
    foreach($abi in $targets.Keys)
    {
        $arch = $targets[$abi]
        $path = "$output\payload\lib\$abi"
        New-Item $path -ItemType Directory -Force | Out-Null
        Invoke-Tool $compiler "--target=$arch-linux-android23" -std=c99 -Os -fPIC -shared -fvisibility=hidden -Wall -Wextra -Werror -Iinclude -Ibackends src/core.c src/input.c src/draw.c backends/host.c examples/widget_factory.c android/bridge.c -ljnigraphics '-Wl,-z,max-page-size=16384,--no-undefined,-s' -o "$path\libfeather.so"
    }

    Invoke-Tool javac -encoding UTF-8 -source 8 -target 8 -bootclasspath $api -d "$output\classes" android/Factory.java
    Invoke-Tool jar cf "$output\code.jar" -C "$output\classes" .
    Invoke-Tool "$tools\d8.bat" --min-api 23 --lib $api --output "$output\payload" "$output\code.jar"
    Invoke-Tool "$tools\aapt2.exe" link -I $api --manifest android/AndroidManifest.xml -o "$output\base.apk"
    Invoke-Tool jar uf "$output\base.apk" -C "$output\payload" classes.dex -C "$output\payload" lib
    Invoke-Tool "$tools\zipalign.exe" -f -P 16 4 "$output\base.apk" "$output\aligned.apk"

    # Use a project-local demo certificate. Never sign with a developer's personal key.
    $key = "$output\factory.keystore"
    if(!(Test-Path $key))
    {
        Invoke-Tool keytool -genkeypair -alias factory -keystore $key -storepass android -keypass android -keyalg RSA -keysize 2048 -validity 3650 -dname 'CN=FeatherGUI Demo'
    }
    Invoke-Tool "$tools\apksigner.bat" sign --ks $key --ks-pass pass:android --out "$output\FeatherGUI.apk" "$output\aligned.apk"
    Invoke-Tool "$tools\apksigner.bat" verify --verbose "$output\FeatherGUI.apk"
}
finally
{
    Pop-Location
}
