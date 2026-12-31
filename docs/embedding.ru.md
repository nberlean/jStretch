# Как встроить jStretch в программу

[English](embedding.en.md) · [Главная страница](../README.ru.md) · [Справочник](reference.ru.md)

1. [Какой файл нужен](#1-какой-файл-нужен)
2. [Системы сборки](#2-системы-сборки): CMake, Visual Studio, gcc и clang, Xcode, JUCE, плагины
3. [.NET и Python](#3-net-и-python)
4. [Другие языки](#other-languages): Rust, Go, Java, Delphi
5. [Что отдавать пользователям](#5-что-отдавать-пользователям)
6. [Схема для программы](#6-схема-для-программы): фон, прогресс, отмена, кэш
7. [Длинные файлы, много вызовов, потоки](#7-длинные-файлы-много-вызовов-потоки)
8. [Если что-то не работает](#8-если-что-то-не-работает)
9. [Переход на следующую версию](#9-переход-на-следующую-версию)

В примерах распакованный архив лежит в папке `third_party/jStretch-2.0.0` вашего проекта.

## 1. Какой файл нужен

| Ваша программа | С чем собирать | Что лежит рядом с программой |
|---|---|---|
| Windows | `lib/windows-x64/jstretch.lib` | `jstretch.dll` |
| macOS, C, C++, Objective-C | `lib/macos/libjstretch.a` | ничего |
| macOS, Swift | пакет `swift/JStretchKit` | ничего |
| Linux | `lib/linux-x64/libjstretch.so` | `libjstretch.so` |
| C#, Python, Java | ни с чем, файл загружается во время работы | `jstretch.dll`, `libjstretch.dylib` или `libjstretch.so` |

Для Windows и Linux на ARM берите папки `windows-arm64` и `linux-arm64`. Файлы для macOS годятся для обоих процессоров. Статической библиотеки для Windows и Linux нет. Программа должна быть 64-битной.

## 2. Системы сборки

### CMake

```cmake
find_package(jstretch 2.0 CONFIG REQUIRED PATHS third_party/jStretch-2.0.0)
target_link_libraries(app PRIVATE jstretch::jstretch)
add_custom_command(TARGET app POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${jstretch_LIBRARY_FILE} $<TARGET_FILE_DIR:app>)
set_target_properties(app PROPERTIES BUILD_RPATH "$<IF:$<PLATFORM_ID:Darwin>,@executable_path,$ORIGIN>")
```

Третья строка кладёт библиотеку рядом с программой, четвёртая говорит macOS и Linux искать её там. Эти же строки работают на любой системе. На macOS вместо этого можно взять `jstretch::static`; тогда последние две строки не нужны.

Как подпапка, без `find_package`:

```cmake
add_subdirectory(third_party/jStretch-2.0.0/cmake)
target_link_libraries(app PRIVATE jstretch::jstretch)
```

Через FetchContent (CMake 3.18 и новее), с адреса выпуска; `URL` принимает и ZIP, который вы храните сами:

```cmake
include(FetchContent)
FetchContent_Declare(jstretch SOURCE_SUBDIR cmake
  URL https://github.com/nberlean/jStretch/releases/download/v2.0.0/jStretch-2.0.0.zip)
FetchContent_MakeAvailable(jstretch)
target_link_libraries(app PRIVATE jstretch::jstretch)
```

Ни в одном из трёх способов ничего не компилируется. Законченный проект — `examples/CMakeLists.txt`.

### Visual Studio

Свойства проекта, конфигурация x64:

1. C/C++ → Общие (General) → Additional Include Directories: `third_party\jStretch-2.0.0\include`
2. Компоновщик (Linker) → Общие (General) → Additional Library Directories: `third_party\jStretch-2.0.0\lib\windows-x64`
3. Компоновщик (Linker) → Ввод (Input) → Additional Dependencies: `jstretch.lib`
4. События сборки (Build Events) → Post-Build Event: `copy /Y "$(ProjectDir)third_party\jStretch-2.0.0\lib\windows-x64\jstretch.dll" "$(OutDir)"`

Библиотека времени выполнения вашего проекта (`/MD` или `/MT`) не важна: через интерфейс не проходят ни память, ни объекты C++.

### gcc и clang

```sh
J=third_party/jStretch-2.0.0
# Linux
cc -I$J/include app.c -L$J/lib/linux-x64 -ljstretch -Wl,-rpath,'$ORIGIN' -o app && cp $J/lib/linux-x64/libjstretch.so .
# macOS, статически: один файл, копировать нечего
clang -DJSTRETCH_STATIC -I$J/include app.c $J/lib/macos/libjstretch.a -lc++ -o app
# macOS, динамически
clang -I$J/include app.c $J/lib/macos/libjstretch.dylib -Wl,-rpath,@executable_path -o app && cp $J/lib/macos/libjstretch.dylib .
```

### Xcode

**Swift, с пакетом** (Xcode 16 или новее). File → Add Package Dependencies → Add Local, выберите `swift/JStretchKit`, добавьте продукт `JStretchKit` к своей цели (target), `import JStretchKit`. В другом пакете: `.package(path: "third_party/jStretch-2.0.0/swift/JStretchKit")`.

**Swift, без пакета.** Перетащите `swift/JStretchKit/JStretchCore.xcframework` в цель («Do Not Embed»: он статический) и добавьте `JStretch.swift` и `JPitch.swift` из `swift/JStretchKit/Sources/JStretchKit`. Тогда они входят в ваш собственный модуль, импорт не нужен.

**C, C++, Objective-C.** Перетащите `lib/macos/libjstretch.a` в цель. Настройки сборки: Header Search Paths `third_party/jStretch-2.0.0/include`, Preprocessor Macros `JSTRETCH_STATIC=1`, Other Linker Flags `-lc++`.

### JUCE

```cmake
find_package(jstretch 2.0 CONFIG REQUIRED PATHS third_party/jStretch-2.0.0)
if(APPLE)
  target_link_libraries(MyApp PRIVATE jstretch::static)
else()
  target_link_libraries(MyApp PRIVATE jstretch::jstretch)
  add_custom_command(TARGET MyApp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${jstretch_LIBRARY_FILE} $<TARGET_FILE_DIR:MyApp>)
endif()
```

`AudioBuffer<float>` хранит звук так, как нужно библиотеке, поэтому ничего не копируется. Место этой работы — задание в `ThreadPool`:

```cpp
struct StretchJob : juce::ThreadPoolJob
{
    StretchJob (juce::AudioBuffer<float> sound, double rate, double newLengthByOld)
        : ThreadPoolJob ("jStretch"), source (std::move (sound)), sampleRate (rate), ratio (newLengthByOld) {}
    ~StretchJob() override { jstretch_cancel_free (button); }

    void cancel() { jstretch_cancel_now (button); }                    // из любого потока

    JobStatus runJob() override
    {
        const auto frames = jstretch_output_frames (source.getNumSamples(), ratio);
        result.setSize (source.getNumChannels(), (int) frames);
        jstretch_options o;
        jstretch_options_init (&o, sizeof (o));
        o.cancel = button;
        o.user = this;
        o.progress = [] (void* user, double done) { static_cast<StretchJob*> (user)->progress = done; };
        status = jstretch_render_with (source.getArrayOfReadPointers(), source.getNumChannels(), source.getNumSamples(), 1, sampleRate, ratio, &o,
                                       result.getArrayOfWritePointers(), frames, 1, nullptr, nullptr, nullptr);
        return jobHasFinished;                                         // сначала смотрите `status`, потом `result`
    }

    juce::AudioBuffer<float> source, result;
    const double sampleRate, ratio;
    std::atomic<double> progress { 0 };
    std::atomic<jstretch_status> status { JSTRETCH_FAILED };
    jstretch_cancel* const button = jstretch_cancel_new();
};
```

Чтобы остановить: `job.cancel(); pool.removeJob (&job, true, 2000);`.

### Плагины

- **Никогда не вызывайте библиотеку в `processBlock`** и в любом другом аудиоколбэке. Она выделяет память, запускает потоки, и ей нужен весь звук. Рендерите в фоновом потоке, а колбэк пусть играет готовый результат.
- **macOS: берите статическую библиотеку.** Плагин живёт в процессе хоста; когда код лежит внутри плагина, искать ничего не нужно, и два плагина с разными версиями не встречаются.
- **Windows:** DLL рядом с плагином сама не находится, потому что Windows ищет рядом с хостом. Загрузите её по полному пути: добавьте компоновщику `/DELAYLOAD:jstretch.dll` и `delayimp.lib`, а в один исходный файл плагина это:

```cpp
#include <windows.h>
#include <delayimp.h>
#include <string.h>
#include <wchar.h>
static FARPROC WINAPI besideMe(unsigned what, PDelayLoadInfo info) {
    if (what != dliNotePreLoadLibrary || _stricmp(info->szDll, "jstretch.dll") != 0) return nullptr;
    HMODULE me = nullptr;
    wchar_t path[2048];
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&besideMe), &me);
    const DWORD n = GetModuleFileNameW(me, path, 2000);
    wchar_t* slash = n > 0 && n < 2000 ? wcsrchr(path, L'\\') : nullptr;
    if (!slash) return nullptr;
    wcscpy_s(slash + 1, 2048 - (slash + 1 - path), L"jstretch.dll");
    return reinterpret_cast<FARPROC>(LoadLibraryW(path));
}
extern "C" const PfnDliHook __pfnDliNotifyHook2 = besideMe;
```

- **Linux:** `libjstretch.so` рядом с плагином и `-Wl,-rpath,'$ORIGIN'` при сборке. Если два плагина в одном хосте приносят файл с одним и тем же именем, Linux берёт для обоих тот, который загружен первым.

## 3. .NET и Python

### .NET

`csharp/JStretch.cs` (длина и высота) и `csharp/JPitch.cs` (ноты голоса) — обычные исходные файлы для .NET Framework 4.6.1 и новее, .NET Core и .NET 5 и новее. Каждый работает и сам по себе. Если архив лежит вне папки проекта:

```xml
<ItemGroup>
  <Compile Include="..\third_party\jStretch-2.0.0\csharp\*.cs" />
  <None Include="..\third_party\jStretch-2.0.0\lib\windows-x64\jstretch.dll" Link="jstretch.dll" CopyToOutputDirectory="PreserveNewest" />
</ItemGroup>
```

Внутри папки проекта файлы `.cs` находятся и без первой строки. На macOS файл — `lib/macos/libjstretch.dylib`, на Linux — `lib/linux-x64/libjstretch.so`; копируйте файл той системы, для которой собираете, имя в коде остаётся `jstretch`. В .NET Framework поставьте платформу x64 (или выключите «Prefer 32-bit»).

```csharp
var progress = new Progress<double>(d => bar.Value = d);                  // создан в потоке окна: там он и вызывается
try
{
    var o = new JStretch.Options { Semitones = 2, Progress = progress };
    JStretch.Result r = await Task.Run(() => JStretch.Engine.Stretch(samples, 2, 44100, 1.25, o, cancel.Token));
    Use(r.Samples);
}
catch (OperationCanceledException) { }                                    // вызван cancel.Cancel()
catch (JStretch.JStretchException e) { Show(e.Message); }
```

### Python

Скопируйте `python/jstretch.py` (и `jpitch.py` для голоса) к своему коду и положите рядом файл библиотеки или назовите путь к нему в переменной окружения `JSTRETCH_LIBRARY`. Внутри архива файл находит библиотеку сам. Нужны Python 3.8 или новее и numpy.

```python
import jstretch, soundfile
x, rate = soundfile.read("song.wav", dtype="float32")
y, mode = jstretch.stretch(x, rate, 1.25, semitones=2, progress=lambda done: print(f"\r{100 * done:.0f} %", end=""))
y /= max(1, abs(y).max())                                                 # 16 бит срезают всё, что выше 1
soundfile.write("new.wav", y, rate)
```

Другие потоки во время вызова работают дальше. Ctrl+C останавливает работу. Чтобы остановить её из другого потока, создайте `button = jstretch.Cancel()`, передайте её как `cancel=button` и вызовите `button.press()`: вызов бросит `jstretch.Cancelled`.

<a id="other-languages"></a>

## 4. Другие языки

`jstretch.h` может использовать любой язык, который умеет вызывать C. Что нужно знать: перечисления — это `int` в 32 бита, соглашение о вызове обычное для C, в `jstretch_options` 64 байта, и сначала её обязательно заполняет `jstretch_options_init`, а массивы во время вызова не должны перемещаться в памяти.

### Rust

`build.rs`:

```rust
fn main() {
    let j = format!("{}/third_party/jStretch-2.0.0/lib", std::env::var("CARGO_MANIFEST_DIR").unwrap());
    match std::env::var("CARGO_CFG_TARGET_OS").unwrap().as_str() {
        "macos" => println!("cargo:rustc-link-arg={j}/macos/libjstretch.a\ncargo:rustc-link-lib=c++"),
        "windows" => println!("cargo:rustc-link-search=native={j}/windows-x64\ncargo:rustc-link-lib=dylib=jstretch"),
        _ => println!("cargo:rustc-link-search=native={j}/linux-x64\ncargo:rustc-link-lib=dylib=jstretch\ncargo:rustc-link-arg=-Wl,-rpath,$ORIGIN"),
    }
}
```

`src/main.rs`:

```rust
use std::ffi::{c_char, c_void, CStr};

#[repr(C)]
struct Options {
    size: u32, mode: i32, allow: u32, drum_ring: f32, cancel: *mut c_void,
    cents: f64, formant_cents: f64, formants: i32, threads: i32,
    progress: Option<unsafe extern "C" fn(*mut c_void, f64)>, user: *mut c_void,
}
extern "C" {
    fn jstretch_output_frames(frames: i64, ratio: f64) -> i64;
    fn jstretch_status_text(status: i32) -> *const c_char;
    fn jstretch_options_init(options: *mut Options, size: u32);
    fn jstretch_render_with(input: *const *const f32, channels: i32, frames: i64, input_stride: i32, sample_rate: f64, ratio: f64, options: *const Options,
        output: *const *mut f32, output_frames: i64, output_stride: i32, used: *mut i32, passages: *mut c_void, count: *mut i64) -> i32;
}

/// samples: каналы чередуются, один или два.
fn stretch(samples: &[f32], channels: usize, rate: f64, ratio: f64, cents: f64) -> Result<Vec<f32>, String> {
    assert!((1..=2).contains(&channels) && samples.len() % channels == 0);
    unsafe {
        let frames = (samples.len() / channels) as i64;
        let length = jstretch_output_frames(frames, ratio);
        let mut result = vec![0f32; (length as usize * channels).max(2)];
        let input = [samples.as_ptr(), samples.as_ptr().wrapping_add(1)];
        let output = [result.as_mut_ptr(), result.as_mut_ptr().wrapping_add(1)];
        let mut o: Options = std::mem::zeroed();
        jstretch_options_init(&mut o, std::mem::size_of::<Options>() as u32);
        o.cents = cents;
        let status = jstretch_render_with(input.as_ptr(), channels as i32, frames, channels as i32, rate, ratio, &o,
            output.as_ptr(), length, channels as i32, std::ptr::null_mut(), std::ptr::null_mut(), std::ptr::null_mut());
        if status != 0 { return Err(CStr::from_ptr(jstretch_status_text(status)).to_string_lossy().into_owned()); }
        result.truncate(length as usize * channels);
        Ok(result)
    }
}

fn main() {
    let sound: Vec<f32> = (0..88200).map(|i| (i as f32 * 0.03).sin() * 0.3).collect();
    println!("{} samples became {}", sound.len(), stretch(&sound, 1, 44100.0, 1.5, 300.0).unwrap().len());
}
```

### Go

```go
package main

/*
#cgo CFLAGS: -I${SRCDIR}/third_party/jStretch-2.0.0/include
#cgo darwin CFLAGS: -DJSTRETCH_STATIC
#cgo darwin LDFLAGS: ${SRCDIR}/third_party/jStretch-2.0.0/lib/macos/libjstretch.a -lc++
#cgo linux,amd64 LDFLAGS: -L${SRCDIR}/third_party/jStretch-2.0.0/lib/linux-x64 -ljstretch
#cgo windows,amd64 LDFLAGS: -L${SRCDIR}/third_party/jStretch-2.0.0/lib/windows-x64 -ljstretch
#include "jstretch.h"
static jstretch_status stretch(const float* x, int channels, int64_t frames, double rate, double ratio, double cents, float* y, int64_t length) {
	const float* in[2] = {x, x + 1};
	float* out[2] = {y, y + 1};
	jstretch_options o;
	jstretch_options_init(&o, sizeof o);
	o.cents = cents;
	return jstretch_render_with(in, channels, frames, channels, rate, ratio, &o, out, length, channels, 0, 0, 0);
}
*/
import "C"
import (
	"errors"
	"fmt"
	"math"
)

// Stretch принимает один или два канала, отсчёты чередуются.
func Stretch(x []float32, channels int, rate, ratio, cents float64) ([]float32, error) {
	if channels < 1 || channels > 2 || len(x) == 0 || len(x)%channels != 0 {
		return nil, errors.New("expected one or two channels")
	}
	frames := C.int64_t(len(x) / channels)
	length := C.jstretch_output_frames(frames, C.double(ratio))
	y := make([]float32, max(1, int(length)*channels))
	s := C.stretch((*C.float)(&x[0]), C.int(channels), frames, C.double(rate), C.double(ratio), C.double(cents), (*C.float)(&y[0]), length)
	if s != C.JSTRETCH_OK {
		return nil, errors.New(C.GoString(C.jstretch_status_text(s)))
	}
	return y[:int(length)*channels], nil
}

func main() {
	x := make([]float32, 88200)
	for i := range x {
		x[i] = float32(0.3 * math.Sin(0.03*float64(i)))
	}
	y, err := Stretch(x, 1, 44100, 1.5, 300)
	fmt.Println(len(x), "samples became", len(y), err)
}
```

### Java

Java 22 и новее, без дополнительных библиотек. Запускайте с `--enable-native-access=ALL-UNNAMED`.

```java
import java.lang.foreign.*;
import java.lang.invoke.MethodHandle;
import java.nio.file.Path;
import static java.lang.foreign.ValueLayout.*;

public class Stretch {
    /** library: jstretch.dll, libjstretch.so или libjstretch.dylib. samples: каналы чередуются, один или два. */
    static float[] stretch(Path library, float[] samples, int channels, double rate, double ratio, double cents) throws Throwable {
        Linker linker = Linker.nativeLinker();
        try (Arena arena = Arena.ofConfined()) {
            SymbolLookup lib = SymbolLookup.libraryLookup(library, arena);
            MethodHandle outputFrames = linker.downcallHandle(lib.find("jstretch_output_frames").orElseThrow(), FunctionDescriptor.of(JAVA_LONG, JAVA_LONG, JAVA_DOUBLE));
            MethodHandle init = linker.downcallHandle(lib.find("jstretch_options_init").orElseThrow(), FunctionDescriptor.ofVoid(ADDRESS, JAVA_INT));
            MethodHandle render = linker.downcallHandle(lib.find("jstretch_render_with").orElseThrow(), FunctionDescriptor.of(JAVA_INT,
                ADDRESS, JAVA_INT, JAVA_LONG, JAVA_INT, JAVA_DOUBLE, JAVA_DOUBLE, ADDRESS, ADDRESS, JAVA_LONG, JAVA_INT, ADDRESS, ADDRESS, ADDRESS));
            long frames = samples.length / channels, length = (long) outputFrames.invokeExact(frames, ratio);
            MemorySegment x = arena.allocate(4L * samples.length + 4, 16), y = arena.allocate(4L * length * channels + 4, 16);
            MemorySegment.copy(samples, 0, x, JAVA_FLOAT, 0, samples.length);
            MemorySegment in = arena.allocate(16, 8), out = arena.allocate(16, 8), options = arena.allocate(64, 8);
            for (int c = 0; c < 2; c++) { in.setAtIndex(ADDRESS, c, x.asSlice(4L * c)); out.setAtIndex(ADDRESS, c, y.asSlice(4L * c)); }
            init.invokeExact(options, 64);
            options.set(JAVA_DOUBLE, 24, cents);                       // место поля `cents` в jstretch_options
            MemorySegment none = MemorySegment.NULL;
            int status = (int) render.invokeExact(in, channels, frames, channels, rate, ratio, options, out, length, channels, none, none, none);
            if (status != 0) throw new IllegalStateException("jStretch: status " + status);
            return y.asSlice(0, 4L * length * channels).toArray(JAVA_FLOAT);
        }
    }

    public static void main(String[] arguments) throws Throwable {
        float[] x = new float[88200];
        for (int i = 0; i < x.length; i++) x[i] = (float) (0.3 * Math.sin(0.03 * i));
        System.out.println(x.length + " samples became " + stretch(Path.of(arguments[0]), x, 1, 44100, 1.5, 300).length);
    }
}
```

### Delphi

```pascal
const Lib = 'jstretch.dll';
function jstretch_output_frames(frames: Int64; ratio: Double): Int64; cdecl; external Lib;
function jstretch_status_text(status: Integer): PAnsiChar; cdecl; external Lib;
function jstretch_render(input: Pointer; channels: Integer; frames: Int64; inputStride: Integer; sampleRate, ratio: Double; mode: Integer;
  output: Pointer; outputFrames: Int64; outputStride: Integer; used: PInteger): Integer; cdecl; external Lib;

// samples: стерео, каналы чередуются
function Stretch(const samples: TArray<Single>; sampleRate, ratio: Double): TArray<Single>;
var
  source, target: array[0..1] of PSingle;
  frames, length: Int64;
  status: Integer;
begin
  frames := System.Length(samples) div 2;
  length := jstretch_output_frames(frames, ratio);
  SetLength(Result, 2 * length);
  source[0] := @samples[0];  source[1] := @samples[1];
  target[0] := @Result[0];   target[1] := @Result[1];
  status := jstretch_render(@source, 2, frames, 2, sampleRate, ratio, 0, @target, length, 2, nil);
  if status <> 0 then raise Exception.Create(string(jstretch_status_text(status)));
end;
```

## 5. Что отдавать пользователям

| Система | Файлы | Примечания |
|---|---|---|
| Windows | `jstretch.dll` рядом с `.exe` | Больше ничего: установщик Visual C++ не нужен. DLL не подписана: подпишите её вместе со своей программой |
| macOS, статически | нет | Код внутри вашей программы и подписывается вместе с ней |
| macOS, динамически | `libjstretch.dylib` в `MyApp.app/Contents/Frameworks` | Собирайте с `-Wl,-rpath,@executable_path/../Frameworks`. Подпишите файл своим сертификатом до самой программы |
| Linux | `libjstretch.so` рядом с программой | Собирайте с `-Wl,-rpath,'$ORIGIN'` или положите туда, где система ищет библиотеки |

Приложите `LICENSE.txt`, для Windows и Linux ещё `THIRD-PARTY.txt`, и назовите jStretch там, где программа называет чужие работы.

```sh
codesign --force --timestamp --options runtime --sign "Developer ID Application: YOUR NAME" MyApp.app/Contents/Frameworks/libjstretch.dylib
```

## 6. Схема для программы

Рендер занимает время, а люди крутят ручки, пока он идёт. В редакторах и плеерах хорошо работает так:

1. **Играть сразу.** Когда меняется темп, продолжайте с простым растяжением, которое работает вживую, из вашего фреймворка или из системы. Оно нужно только до тех пор, пока не готов файл.
2. **Немного подождать.** Начинайте рендер, когда ручка стоит на месте примерно четверть секунды.
3. **Заглянуть в кэш.** Если этот звук уже обработан с такими же настройками, возьмите файл.
4. **Рендерить в фоновом потоке** и показывать прогресс.
5. **Отменить, когда пользователь снова меняет темп.** Старый вызов возвращается сразу (на Mac примерно за 15 мс), после этого начинайте новый.
6. **Подменить.** Когда результат готов, пусть плеер перейдёт на него. Место исходника на секунде `t` стоит в результате на секунде `t × ratio`.
7. **Сохранить результат** в 32 бита float под его ключом.

На C++, один клип, у которого идёт не больше одного рендера, всегда самый новый:

```cpp
#include "jstretch.hpp"
#include <atomic>
#include <thread>

class Clip {
public:
    // done, failed: вызываются в фоновом потоке
    Clip(std::vector<float> sound, int channels, double rate, std::function<void(jstretch::Result)> done, std::function<void(std::string)> failed)
        : sound(std::move(sound)), channels(channels), rate(rate), done(std::move(done)), failed(std::move(failed)) {}
    ~Clip() { stop(); }

    void change(double ratio, double semitones) {               // из потока окна
        stop();
        progress = 0;
        cancel.reset(new jstretch::Cancel);                     // нажатая кнопка остаётся нажатой: каждый раз новая
        worker = std::thread([this, ratio, semitones] {
            jstretch::Options o;
            o.semitones(semitones);
            o.cancel = cancel.get();
            o.progress = [this](double part) { progress = part; };
            try {
                done(jstretch::stretch(sound, channels, rate, ratio, o));
            } catch (const jstretch::Error& e) {
                if (e.status != JSTRETCH_CANCELLED) failed(e.what());
            } catch (const std::exception& e) { failed(e.what()); }        // нет памяти для результата
        });
    }
    void stop() { if (worker.joinable()) { cancel->press(); worker.join(); } }

    std::atomic<double> progress{0};                            // от 0 до 1, для таймера окна
private:
    const std::vector<float> sound;
    const int channels;
    const double rate;
    const std::function<void(jstretch::Result)> done;
    const std::function<void(std::string)> failed;
    std::unique_ptr<jstretch::Cancel> cancel;
    std::thread worker;
};
```

**Ключ кэша** должен содержать всё, что меняет звук: исходник, версию библиотеки и все настройки. Число потоков звук не меняет. На Python:

```python
import hashlib, jstretch
def key(x, rate, ratio, **options):
    settings = (x.shape, str(x.dtype), rate, ratio, sorted(options.items()), jstretch.__version__)
    return hashlib.sha256(x.tobytes() + repr(settings).encode()).hexdigest()
```

**Громкость.** Пики могут вырасти на несколько дБ. В 32 битах float ничего не теряется; перед 16 или 24 битами, AAC или MP3 убавьте весь результат, одним числом для всех каналов и по всей длине:

```cpp
float top = 1;
for (float v : result.samples) top = std::max(top, std::abs(v));
for (float& v : result.samples) v /= top;                       // ничего не меняет, если все отсчёты не выше 1
```

Если несколько клипов звучат вместе, берите для них одно общее число, иначе изменится их баланс.

## 7. Длинные файлы, много вызовов, потоки

- **Память.** Исходник и результат лежат в памяти целиком, и движку нужно своё место, которое растёт с длиной. Сколько, говорит таблица на [главной странице](../README.ru.md). Если памяти не хватит, вы получите `JSTRETCH_NO_MEMORY`; на Linux система может завершить программу раньше.
- **Части.** Кусок, обработанный отдельно, не равен тому же куску целого результата. Режьте длинную запись только там, где тишина.
- **Несколько вызовов** могут идти одновременно. У каждого свои потоки, обычно по числу ядер, не больше 64. Если вызовов сразу несколько, поделите ядра через `threads`: результат остаётся тем же бит в бит.
- **Приоритет.** Все потоки вызова работают с приоритетом того потока, который его сделал: на macOS это класс обслуживания (QoS), на Windows приоритет потока, на Linux его niceness. Вызывайте из потока с низким приоритетом, и остальная программа и компьютер останутся быстрыми. В Swift это приоритет задачи.
- **`progress`** вызывает тот поток, который сделал вызов, а не поток вашего окна. Запомните число и вернитесь; не начинайте внутри другой рендер. Единственная функция библиотеки, которую там можно вызывать, — `jstretch_cancel_now`.

## 8. Если что-то не работает

Вызов отдаёт либо `JSTRETCH_OK`, либо код с текстом (`jstretch_status_text`), обёртки бросают его как исключение. При любом коде, кроме OK, выход недействителен. Все коды и их причины: [справочник](reference.ru.md#коды-состояния).

| Что вы видите | Почему |
|---|---|
| Windows: "jstretch.dll was not found" | Файл не лежит рядом с `.exe`, или плагин не загрузил его по полному пути |
| Windows: ошибка 0xc000007b, C#: `BadImageFormatException` | 32-битная программа или DLL от другого процессора |
| macOS: "Library not loaded: @rpath/libjstretch.dylib" | Нет rpath, или файл лежит не там, куда он указывает |
| macOS: "cannot be opened", "damaged" | Метка скачанного файла: `xattr -dr com.apple.quarantine third_party/jStretch-2.0.0` |
| Linux: "cannot open shared object file" | Нет rpath `$ORIGIN`, или оболочка подставила что-то вместо `$ORIGIN`: возьмите его в одинарные кавычки |
| Linux: "GLIBC_2.17 not found", "not found" на Alpine | Система старше glibc 2.17 или система на musl; обе не поддерживаются |
| `JSTRETCH_BAD_ARGUMENT` без видимой причины | Не вызвана `jstretch_options_init`, или число выходных кадров не то, которое отдаёт `jstretch_output_frames` |

Запустите на этом компьютере `lib/<система>/selftest`: он скажет, работает ли там сама библиотека.

## 9. Переход на следующую версию

- **Замените файл.** Интерфейс на C только растёт. Программа, собранная с 1.0–1.3, работает с файлом 2.0.0 без пересборки. Заголовок и обёртки могут быть старше библиотеки, но не новее.
- **Звук меняется** вместе с версией. Готовые файлы остаются как есть; кэшу нужна версия в ключе. Если проект вашего пользователя должен годами звучать одинаково, храните готовый результат, а не только настройки.
- **Новая программа со старой библиотекой** работает, пока не просит того, чего эта библиотека не знает; тогда она получает `JSTRETCH_BAD_ARGUMENT`. `jstretch_version()` говорит, какая версия загружена.
- Прочитайте [CHANGELOG.md](../CHANGELOG.md) (на английском).
