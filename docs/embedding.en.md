# Put jStretch into an application

[Русский](embedding.ru.md) · [Front page](../README.md) · [Reference](reference.en.md)

1. [Which file you need](#1-which-file-you-need)
2. [Build systems](#2-build-systems): CMake, Visual Studio, gcc and clang, Xcode, JUCE, plug-ins
3. [.NET and Python](#3-net-and-python)
4. [Other languages](#other-languages): Rust, Go, Java, Delphi
5. [What to ship](#5-what-to-ship)
6. [The pattern for an application](#6-the-pattern-for-an-application): background, progress, cancel, cache
7. [Long files, many calls, threads](#7-long-files-many-calls-threads)
8. [When something goes wrong](#8-when-something-goes-wrong)
9. [Move to a later version](#9-move-to-a-later-version)

In the examples the unpacked archive lies in `third_party/jStretch-2.0.0` of your project.

## 1. Which file you need

| Your program | Link with | Stands beside the program |
|---|---|---|
| Windows | `lib/windows-x64/jstretch.lib` | `jstretch.dll` |
| macOS, C, C++, Objective-C | `lib/macos/libjstretch.a` | nothing |
| macOS, Swift | the package `swift/JStretchKit` | nothing |
| Linux | `lib/linux-x64/libjstretch.so` | `libjstretch.so` |
| C#, Python, Java | nothing, the file is loaded at run time | `jstretch.dll`, `libjstretch.dylib` or `libjstretch.so` |

For Windows and Linux on ARM take the folders `windows-arm64` and `linux-arm64`. The macOS files serve both processors. There is no static library for Windows and Linux. Your program has to be 64-bit.

## 2. Build systems

### CMake

```cmake
find_package(jstretch 2.0 CONFIG REQUIRED PATHS third_party/jStretch-2.0.0)
target_link_libraries(app PRIVATE jstretch::jstretch)
add_custom_command(TARGET app POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${jstretch_LIBRARY_FILE} $<TARGET_FILE_DIR:app>)
set_target_properties(app PROPERTIES BUILD_RPATH "$<IF:$<PLATFORM_ID:Darwin>,@executable_path,$ORIGIN>")
```

The third line puts the library beside the program, the fourth tells macOS and Linux to look there. The same lines work on every system. On macOS you can link `jstretch::static` instead; then you do not need the last two lines.

As a subfolder, without `find_package`:

```cmake
add_subdirectory(third_party/jStretch-2.0.0/cmake)
target_link_libraries(app PRIVATE jstretch::jstretch)
```

With FetchContent (CMake 3.18 and newer), from the address of the release; `URL` also takes a ZIP that you keep yourself:

```cmake
include(FetchContent)
FetchContent_Declare(jstretch SOURCE_SUBDIR cmake
  URL https://github.com/nberlean/jStretch/releases/download/v2.0.0/jStretch-2.0.0.zip)
FetchContent_MakeAvailable(jstretch)
target_link_libraries(app PRIVATE jstretch::jstretch)
```

Nothing is compiled in any of the three ways. A complete project is `examples/CMakeLists.txt`.

### Visual Studio

Project properties, configuration x64:

1. C/C++ → General → Additional Include Directories: `third_party\jStretch-2.0.0\include`
2. Linker → General → Additional Library Directories: `third_party\jStretch-2.0.0\lib\windows-x64`
3. Linker → Input → Additional Dependencies: `jstretch.lib`
4. Build Events → Post-Build Event: `copy /Y "$(ProjectDir)third_party\jStretch-2.0.0\lib\windows-x64\jstretch.dll" "$(OutDir)"`

The runtime library of your project (`/MD` or `/MT`) does not matter: no memory and no C++ object crosses the interface.

### gcc and clang

```sh
J=third_party/jStretch-2.0.0
# Linux
cc -I$J/include app.c -L$J/lib/linux-x64 -ljstretch -Wl,-rpath,'$ORIGIN' -o app && cp $J/lib/linux-x64/libjstretch.so .
# macOS, static: one file, nothing to copy
clang -DJSTRETCH_STATIC -I$J/include app.c $J/lib/macos/libjstretch.a -lc++ -o app
# macOS, dynamic
clang -I$J/include app.c $J/lib/macos/libjstretch.dylib -Wl,-rpath,@executable_path -o app && cp $J/lib/macos/libjstretch.dylib .
```

### Xcode

**Swift, with the package** (Xcode 16 or newer). File → Add Package Dependencies → Add Local, choose `swift/JStretchKit`, add the product `JStretchKit` to your target, `import JStretchKit`. In another package: `.package(path: "third_party/jStretch-2.0.0/swift/JStretchKit")`.

**Swift, without the package.** Drag `swift/JStretchKit/JStretchCore.xcframework` into the target ("Do Not Embed": it is static) and add `JStretch.swift` and `JPitch.swift` from `swift/JStretchKit/Sources/JStretchKit`. They then belong to your own module, no import is needed.

**C, C++, Objective-C.** Drag `lib/macos/libjstretch.a` into the target. Build settings: Header Search Paths `third_party/jStretch-2.0.0/include`, Preprocessor Macros `JSTRETCH_STATIC=1`, Other Linker Flags `-lc++`.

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

An `AudioBuffer<float>` has the layout the library wants, so nothing is copied. The work belongs into a job of a `ThreadPool`:

```cpp
struct StretchJob : juce::ThreadPoolJob
{
    StretchJob (juce::AudioBuffer<float> sound, double rate, double newLengthByOld)
        : ThreadPoolJob ("jStretch"), source (std::move (sound)), sampleRate (rate), ratio (newLengthByOld) {}
    ~StretchJob() override { jstretch_cancel_free (button); }

    void cancel() { jstretch_cancel_now (button); }                    // from any thread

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
        return jobHasFinished;                                         // look at `status` first, then at `result`
    }

    juce::AudioBuffer<float> source, result;
    const double sampleRate, ratio;
    std::atomic<double> progress { 0 };
    std::atomic<jstretch_status> status { JSTRETCH_FAILED };
    jstretch_cancel* const button = jstretch_cancel_new();
};
```

To stop it: `job.cancel(); pool.removeJob (&job, true, 2000);`.

### Plug-ins

- **Never call the library in `processBlock`** or any other audio callback. It allocates memory, starts threads and needs the whole sound. Render in a background thread and let the callback play the finished result.
- **macOS: link the static library.** A plug-in lives in the process of a host; with the code inside the plug-in nothing has to be found, and two plug-ins with different versions do not meet.
- **Windows:** the DLL beside a plug-in is not found by itself, because Windows looks beside the host. Load it by its full path: add `/DELAYLOAD:jstretch.dll` and `delayimp.lib` to the linker and this to one source file of the plug-in:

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

- **Linux:** `libjstretch.so` beside the plug-in and `-Wl,-rpath,'$ORIGIN'` when you link it. If two plug-ins in one host bring the file under the same name, Linux uses the one that came first for both.

## 3. .NET and Python

### .NET

`csharp/JStretch.cs` (length and pitch) and `csharp/JPitch.cs` (notes of a voice) are plain source files for .NET Framework 4.6.1 and newer, .NET Core and .NET 5 and newer. Each works alone. If the archive lies outside the folder of the project:

```xml
<ItemGroup>
  <Compile Include="..\third_party\jStretch-2.0.0\csharp\*.cs" />
  <None Include="..\third_party\jStretch-2.0.0\lib\windows-x64\jstretch.dll" Link="jstretch.dll" CopyToOutputDirectory="PreserveNewest" />
</ItemGroup>
```

Inside the folder of the project the `.cs` files are found without the first line. On macOS the file is `lib/macos/libjstretch.dylib`, on Linux `lib/linux-x64/libjstretch.so`; copy the one of the system you build for, the name in the code stays `jstretch`. In .NET Framework set the platform to x64 (or switch "Prefer 32-bit" off).

```csharp
var progress = new Progress<double>(d => bar.Value = d);                  // made in the thread of the window: it is called there
try
{
    var o = new JStretch.Options { Semitones = 2, Progress = progress };
    JStretch.Result r = await Task.Run(() => JStretch.Engine.Stretch(samples, 2, 44100, 1.25, o, cancel.Token));
    Use(r.Samples);
}
catch (OperationCanceledException) { }                                    // cancel.Cancel() was called
catch (JStretch.JStretchException e) { Show(e.Message); }
```

### Python

Copy `python/jstretch.py` (and `jpitch.py` for voices) to your code and put the library file beside it, or name its path in the environment variable `JSTRETCH_LIBRARY`. Inside the archive the file finds the library by itself. It needs Python 3.8 or newer and numpy.

```python
import jstretch, soundfile
x, rate = soundfile.read("song.wav", dtype="float32")
y, mode = jstretch.stretch(x, rate, 1.25, semitones=2, progress=lambda done: print(f"\r{100 * done:.0f} %", end=""))
y /= max(1, abs(y).max())                                                 # 16 bits cut off what stands above 1
soundfile.write("new.wav", y, rate)
```

Other threads go on during the call. Ctrl+C stops the work. To stop it from another thread make a `button = jstretch.Cancel()`, hand it over as `cancel=button` and call `button.press()`: the call raises `jstretch.Cancelled`.

<a id="other-languages"></a>

## 4. Other languages

Every language that can call C can use `jstretch.h`. What you need to know: enumerations are 32-bit `int`, the calling convention is the normal one of C, `jstretch_options` has 64 bytes and must be filled by `jstretch_options_init` first, and the arrays must not move in memory during the call.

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

/// samples: interleaved, one or two channels.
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

// Stretch takes interleaved samples, one or two channels.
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

Java 22 and newer, without extra libraries. Start it with `--enable-native-access=ALL-UNNAMED`.

```java
import java.lang.foreign.*;
import java.lang.invoke.MethodHandle;
import java.nio.file.Path;
import static java.lang.foreign.ValueLayout.*;

public class Stretch {
    /** library: jstretch.dll, libjstretch.so or libjstretch.dylib. samples: interleaved, one or two channels. */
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
            options.set(JAVA_DOUBLE, 24, cents);                       // the place of `cents` in jstretch_options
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

// samples: interleaved stereo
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

## 5. What to ship

| System | Files | Notes |
|---|---|---|
| Windows | `jstretch.dll` beside the `.exe` | Nothing else: it needs no Visual C++ installer. It is not signed: sign it together with your program |
| macOS, static | none | The code is inside your program and is signed with it |
| macOS, dynamic | `libjstretch.dylib` in `MyApp.app/Contents/Frameworks` | Link with `-Wl,-rpath,@executable_path/../Frameworks`. Sign the file with your certificate before the app |
| Linux | `libjstretch.so` beside the program | Link with `-Wl,-rpath,'$ORIGIN'`, or put it where the system looks for libraries |

Add `LICENSE.txt`, for Windows and Linux also `THIRD-PARTY.txt`, and name jStretch where your program names other people's work.

```sh
codesign --force --timestamp --options runtime --sign "Developer ID Application: YOUR NAME" MyApp.app/Contents/Frameworks/libjstretch.dylib
```

## 6. The pattern for an application

A render takes time, and people turn knobs while it runs. This works well in editors and players:

1. **Play at once.** When the tempo changes, go on with a simple stretch that works live, one of your framework or of the system. It is there only until the file is ready.
2. **Wait a moment.** Begin the render when the knob has rested for about a quarter of a second.
3. **Look into the cache.** If this sound has been rendered with the same settings before, take the file.
4. **Render on a background thread**, show the progress.
5. **Cancel when the user changes the tempo again.** The old call comes back at once (on a Mac in about 15 ms), then begin the new one.
6. **Swap.** When the result is ready, let the player go over to it. A place in the source at second `t` stands at second `t × ratio` in the result.
7. **Store the result** as 32-bit float under its key.

In C++, one clip with at most one render running, always the newest:

```cpp
#include "jstretch.hpp"
#include <atomic>
#include <thread>

class Clip {
public:
    // done, failed: called on the background thread
    Clip(std::vector<float> sound, int channels, double rate, std::function<void(jstretch::Result)> done, std::function<void(std::string)> failed)
        : sound(std::move(sound)), channels(channels), rate(rate), done(std::move(done)), failed(std::move(failed)) {}
    ~Clip() { stop(); }

    void change(double ratio, double semitones) {               // from the thread of the window
        stop();
        progress = 0;
        cancel.reset(new jstretch::Cancel);                     // a pressed button stays pressed: a new one every time
        worker = std::thread([this, ratio, semitones] {
            jstretch::Options o;
            o.semitones(semitones);
            o.cancel = cancel.get();
            o.progress = [this](double part) { progress = part; };
            try {
                done(jstretch::stretch(sound, channels, rate, ratio, o));
            } catch (const jstretch::Error& e) {
                if (e.status != JSTRETCH_CANCELLED) failed(e.what());
            } catch (const std::exception& e) { failed(e.what()); }        // no memory for the result
        });
    }
    void stop() { if (worker.joinable()) { cancel->press(); worker.join(); } }

    std::atomic<double> progress{0};                            // 0-1, for a timer of the window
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

**The key of the cache** has to hold everything that changes the sound: the source, the version of the library and all options. The number of threads does not change the sound. In Python:

```python
import hashlib, jstretch
def key(x, rate, ratio, **options):
    settings = (x.shape, str(x.dtype), rate, ratio, sorted(options.items()), jstretch.__version__)
    return hashlib.sha256(x.tobytes() + repr(settings).encode()).hexdigest()
```

**Loudness.** Peaks may rise by some dB. In 32-bit float nothing is lost; before 16 or 24 bits, AAC or MP3 turn the whole result down, by one number for all channels and all of its length:

```cpp
float top = 1;
for (float v : result.samples) top = std::max(top, std::abs(v));
for (float& v : result.samples) v /= top;                       // changes nothing if no sample stands above 1
```

If several clips belong together, use one common number for them, or their balance changes.

## 7. Long files, many calls, threads

- **Memory.** Source and result lie in memory as a whole, and the engine needs room of its own that grows with the length. The table in the [front page](../README.md) says how much. If it is not enough, you get `JSTRETCH_NO_MEMORY`; on Linux the system may end the program before that.
- **Parts.** A piece rendered alone is not the same as that piece of the whole result. Cut a long recording only where it is silent.
- **Several calls** may run at the same time. Each has threads of its own, normally as many as there are cores, at most 64. If several calls run at once, divide the cores with `threads`: the result stays the same bit for bit.
- **Priority.** All threads of a call work with the priority of the thread that made it: on macOS its class of service (QoS), on Windows its thread priority, on Linux its niceness. Call from a thread of low priority, and the rest of your program and of the computer stays quick. In Swift it is the priority of the task.
- **`progress`** is called by the thread that made the call, not by the one of your window. Store the number and return; do not begin another render inside it. The only function of the library to call there is `jstretch_cancel_now`.

## 8. When something goes wrong

A call either gives `JSTRETCH_OK` or a code with a text (`jstretch_status_text`), the wrappers throw it as an exception. After any other status than OK the output is not valid. All codes and their causes: [reference](reference.en.md#status-codes).

| What you see | Why |
|---|---|
| Windows: "jstretch.dll was not found" | It does not stand beside the `.exe`, or a plug-in did not load it by its full path |
| Windows: error 0xc000007b, C#: `BadImageFormatException` | A 32-bit program, or the DLL of the other processor |
| macOS: "Library not loaded: @rpath/libjstretch.dylib" | The rpath is missing, or the file is not where it points |
| macOS: "cannot be opened", "damaged" | The mark of a download: `xattr -dr com.apple.quarantine third_party/jStretch-2.0.0` |
| Linux: "cannot open shared object file" | The rpath `$ORIGIN` is missing, or a shell has replaced `$ORIGIN`: put it into single quotes |
| Linux: "GLIBC_2.17 not found", "not found" on Alpine | A system older than glibc 2.17, or one with musl; both are not supported |
| `JSTRETCH_BAD_ARGUMENT` for no clear reason | `jstretch_options_init` was not called, or the number of output frames is not that of `jstretch_output_frames` |

Run `lib/<system>/selftest` on the computer in question: it says whether the library itself works there.

## 9. Move to a later version

- **Replace the file.** The C interface only grows. A program built against 1.0 to 1.3 runs with the file of 2.0.0 without being compiled again. Header and wrappers may be older than the library, not newer.
- **The sound changes** with the version. Rendered files stay as they are; caches need the version in their key. If a project of your user has to sound the same for years, keep the rendered result, not only the settings.
- **A newer program with an older library** works as long as it does not ask for something that library does not know; then it gets `JSTRETCH_BAD_ARGUMENT`. `jstretch_version()` says which one is loaded.
- Read [CHANGELOG.md](../CHANGELOG.md).
