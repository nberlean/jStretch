// The Swift side of jStretch 2.0.0. This file may be used, changed and copied freely; the engine itself (JStretchCore) is
// closed freeware, see LICENSE.txt.
import Accelerate
import AVFoundation
import JStretchCore

/// Changes length and pitch of a sound, one without the other.
public enum JStretch {
    /// New length / old length.
    public static let ratios: ClosedRange<Double> = JSTRETCH_MIN_RATIO...JSTRETCH_MAX_RATIO
    /// How far the pitch may move, in cents: an octave up and down.
    public static let pitches: ClosedRange<Double> = -JSTRETCH_MAX_CENTS...JSTRETCH_MAX_CENTS
    public static let version = String(cString: jstretch_version())

    /// The ratio for a playback speed: 1.25 gives 0.8. Nil outside 0.05-20.
    public static func ratio(forSpeed speed: Double) -> Double? {
        let ratio = 1 / speed
        return ratios.contains(ratio) ? ratio : nil
    }

    public enum Mode: String, Sendable, CaseIterable, Codable {
        /// Listens and chooses; in a long recording the choice may change along the way.
        case auto
        /// Whole songs and everything mixed.
        case universal
        /// One voice or one melody instrument, without drums.
        case solo
        /// Drums and percussion.
        case drums
        /// Pads, chords, bass.
        case tonal

        fileprivate var core: jstretch_mode {
            switch self {
            case .auto: JSTRETCH_AUTO
            case .universal: JSTRETCH_UNIVERSAL
            case .solo: JSTRETCH_SOLO
            case .drums: JSTRETCH_DRUMS
            case .tonal: JSTRETCH_TONAL
            }
        }
        fileprivate init(_ core: jstretch_mode) {
            self = Mode.allCases.first { $0.core == core } ?? .universal
        }
    }

    /// Where the colour of a voice or an instrument goes when the pitch moves.
    public enum Formants: Sendable, Equatable {
        /// It stays; only drums alone go along, as on a sampler.
        case auto
        /// It stays.
        case keep
        /// It goes along with the pitch, as on a tape.
        case move
        /// It moves by so many cents, -1200 to 1200, also when the pitch stays: up is a smaller throat, down a larger one.
        case cents(Double)
    }

    /// Called now and then by the thread that works, with 0-1 that never falls. It should return quickly. If it throws, the work is stopped and the
    /// error comes out of the call.
    public typealias Progress = (Double) throws -> Void

    /// What may be wished: `Options.without(.drums)` never takes the drum mode, `Options.pitch(semitones: 3)` goes three semitones up.
    public struct Options: Sendable, Equatable {
        public var mode: Mode
        /// The modes that `.auto` may take. Nil: all of them, also those that later versions bring.
        public var allow: Set<Mode>?
        /// 0-1: strokes die away as they were recorded (1) or with the music (0).
        public var drumRing: Float
        /// How far the pitch moves, -1200 to 1200; 100 = a semitone. The length is the ratio alone.
        public var cents = 0.0
        /// The same number in semitones, -12 to 12.
        public var semitones: Double {
            get { cents / 100 }
            set { cents = 100 * newValue }
        }
        public var formants = Formants.auto
        /// At most so many, the calling one included; 0: one for every core. The result is the same with any number.
        public var threads = 0
        public init(mode: Mode = .auto, allow: Set<Mode>? = nil, drumRing: Float = 1) {
            self.mode = mode
            self.allow = allow
            self.drumRing = drumRing
        }
        public static func without(_ modes: Mode..., drumRing: Float = 1) -> Options {
            Options(allow: Set(Mode.allCases).subtracting(modes).subtracting([.auto]), drumRing: drumRing)
        }
        public static func pitch(semitones: Double, formants: Formants = .auto) -> Options {
            var o = Options()
            o.semitones = semitones
            o.formants = formants
            return o
        }

        fileprivate var core: jstretch_options {
            var o = jstretch_options()
            jstretch_options_init(&o, UInt32(MemoryLayout<jstretch_options>.size))
            o.mode = Int32(mode.core.rawValue)
            if let allow { o.allow = allow.reduce(0) { $0 | ($1 == .auto ? 0 : 1 << (UInt32($1.core.rawValue) - 1)) } }
            o.drum_ring = drumRing
            o.cents = cents
            switch formants {
            case .auto: o.formants = JSTRETCH_FORMANTS_AUTO
            case .keep: o.formants = JSTRETCH_FORMANTS_KEEP
            case .move: o.formants = JSTRETCH_FORMANTS_MOVE
            case .cents(let own):
                o.formants = JSTRETCH_FORMANTS_CENTS
                o.formant_cents = own
            }
            o.threads = Int32(clamping: threads)
            return o
        }
    }

    /// What was played where: frames of the source.
    public struct Passage: Sendable, Equatable {
        public var frames: Range<Int>
        public var mode: Mode
    }

    /// One or two channels of equal length.
    public struct Sound: Sendable {
        public var channels: [[Float]]
        public var sampleRate: Double
        public init(channels: [[Float]], sampleRate: Double) {
            self.channels = channels
            self.sampleRate = sampleRate
        }
        public var frames: Int { channels.first?.count ?? 0 }
        /// The highest sample of all channels. A stretched loud master stands up to about 1.6 where the source had 1.
        public var peak: Float { channels.reduce(0) { max($0, vDSP.maximumMagnitude($1)) } }
        /// The whole sound turned down so that nothing stands above `top`: before it goes into 16 or 24 bits or AAC, which would cut the peaks
        /// off. A sound that is low enough stays as it is.
        public func lowered(to top: Float = 1) -> Sound {
            let high = peak
            return high > top && high.isFinite ? Sound(channels: channels.map { vDSP.multiply(top / high, $0) }, sampleRate: sampleRate) : self
        }
    }

    public enum Failure: Error, Equatable, LocalizedError {
        case engine(code: Int, message: String)
        case channelsDiffer
        case unreadable(String)
        public var errorDescription: String? {
            switch self {
            case .engine(_, let message): message
            case .channelsDiffer: "The channels have different lengths"
            case .unreadable(let what): what
            }
        }
    }

    /// Stretches a whole sound. Blocks and uses all cores: not for the main thread and never for an audio callback.
    /// `mode` in the answer is the one that was taken, for `.auto` the one that covers most of the sound.
    public static func render(_ sound: Sound, ratio: Double, mode: Mode = .auto) throws -> (sound: Sound, mode: Mode) {
        let result = try render(sound, ratio: ratio, options: Options(mode: mode))
        return (result.sound, result.mode)
    }

    /// The same with options; the answer also tells what was played where.
    public static func render(_ sound: Sound, ratio: Double, options: Options) throws -> (sound: Sound, mode: Mode, passages: [Passage]) {
        try render(sound, ratio: ratio, options: options, progress: nil)
    }
    /// The same with a listener.
    public static func render(_ sound: Sound, ratio: Double, options: Options, progress: Progress?) throws -> (sound: Sound, mode: Mode, passages: [Passage]) {
        try render(sound, ratio: ratio, options: options, listener: Listener(progress))
    }

    private static func render(_ sound: Sound, ratio: Double, options: Options, listener: Listener) throws -> (sound: Sound, mode: Mode, passages: [Passage]) {
        let frames = sound.frames
        guard sound.channels.allSatisfy({ $0.count == frames }) else { throw Failure.channelsDiffer }
        let length = Int(jstretch_output_frames(Int64(frames), ratio))
        var used = JSTRETCH_AUTO
        var status = JSTRETCH_OK
        var wish = options.core
        (wish.cancel, wish.progress, wish.user) = (listener.core, listener.call, listener.me)
        var parts = [jstretch_passage](repeating: jstretch_passage(), count: sound.sampleRate > 1 ? Int(Double(frames) / sound.sampleRate) + 2 : 1)
        var many = Int64(parts.count)
        // Output channels stand one after another in one block and are split afterwards.
        let joined = [Float](unsafeUninitializedCapacity: max(1, length * sound.channels.count)) { out, count in
            let targets = (0..<sound.channels.count).map { out.baseAddress! + $0 * length } as [UnsafeMutablePointer<Float>?]
            status = withPointers(to: sound.channels) { sources in
                jstretch_render_with(sources, Int32(sound.channels.count), Int64(frames), 1, sound.sampleRate, ratio, &wish,
                                     targets, Int64(length), 1, &used, &parts, &many)
            }
            count = status == JSTRETCH_OK ? length * sound.channels.count : 0
        }
        try listener.finish()
        try check(status)
        let channels = (0..<sound.channels.count).map { Array(joined[$0 * length..<($0 + 1) * length]) }
        let passages = parts.prefix(Int(many)).map { Passage(frames: Int($0.from)..<Int($0.to), mode: Mode(jstretch_mode(rawValue: jstretch_mode.RawValue($0.mode)))) }
        return (Sound(channels: channels, sampleRate: sound.sampleRate), Mode(used), passages)
    }

    /// The same without blocking the caller. A cancelled task stops the work within a fraction of a second and throws `CancellationError`.
    public static func stretched(_ sound: Sound, ratio: Double, mode: Mode = .auto) async throws -> (sound: Sound, mode: Mode) {
        let result = try await stretched(sound, ratio: ratio, options: Options(mode: mode))
        return (result.sound, result.mode)
    }
    public static func stretched(_ sound: Sound, ratio: Double, options: Options) async throws -> (sound: Sound, mode: Mode, passages: [Passage]) {
        try await stretched(sound, ratio: ratio, options: options, progress: nil)
    }
    /// `progress` is called by the thread that works, not by the main actor.
    public static func stretched(_ sound: Sound, ratio: Double, options: Options, progress: (@Sendable (Double) throws -> Void)?) async throws -> (sound: Sound, mode: Mode, passages: [Passage]) {
        let listener = Listener(progress)
        return try await withTaskCancellationHandler {
            try await aside { try render(sound, ratio: ratio, options: options, listener: listener) }
        } onCancel: {
            listener.press()
        }
    }

    /// Any sound file macOS can read, mono or stereo, to a new 32-bit float WAV. An existing file is replaced once the result is ready.
    /// `peak`: if given, the whole result is turned down so that nothing stands above it (`Sound.lowered`).
    @discardableResult
    public static func stretch(fileAt source: URL, to destination: URL, ratio: Double, mode: Mode = .auto, peak: Float? = nil) async throws -> Mode {
        try await stretch(fileAt: source, to: destination, ratio: ratio, options: Options(mode: mode), peak: peak)
    }
    @discardableResult
    public static func stretch(fileAt source: URL, to destination: URL, ratio: Double, options: Options, peak: Float? = nil) async throws -> Mode {
        try await stretch(fileAt: source, to: destination, ratio: ratio, options: options, peak: peak, progress: nil)
    }
    @discardableResult
    public static func stretch(fileAt source: URL, to destination: URL, ratio: Double, options: Options, peak: Float? = nil,
                               progress: (@Sendable (Double) throws -> Void)?) async throws -> Mode {
        let sound = try await aside { try read(source) }
        let result = try await stretched(sound, ratio: ratio, options: options, progress: progress)
        try await aside { try write(peak.map { result.sound.lowered(to: $0) } ?? result.sound, to: destination) }
        return result.mode
    }

    /// Only listens: which of the allowed modes `.auto` would take at this ratio and pitch, and how much the sound is of each kind (0-1).
    public static func detect(_ sound: Sound, ratio: Double = 1, options: Options = Options()) throws -> (mode: Mode, share: [Mode: Float]) {
        guard sound.channels.allSatisfy({ $0.count == sound.frames }) else { throw Failure.channelsDiffer }
        var mode = JSTRETCH_AUTO
        var share = [Float](repeating: 0, count: 4)
        var wish = options.core
        try check(withPointers(to: sound.channels) {
            jstretch_detect_with($0, Int32(sound.channels.count), Int64(sound.frames), 1, sound.sampleRate, ratio, &wish, &mode, &share)
        })
        return (Mode(mode), [.universal: share[0], .solo: share[1], .drums: share[2], .tonal: share[3]])
    }

    // MARK: - Files

    public static func read(_ url: URL) throws -> Sound {
        let file = try AVAudioFile(forReading: url, commonFormat: .pcmFormatFloat32, interleaved: false)
        let format = file.processingFormat
        guard file.length > 0, file.length <= AVAudioFramePosition(JSTRETCH_MAX_FRAMES), format.channelCount <= 2,
              let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 1 << 16) else {
            throw Failure.unreadable("Expected a mono or stereo sound: \(url.lastPathComponent)")
        }
        var channels = [[Float]](repeating: [], count: Int(format.channelCount))
        for c in channels.indices { channels[c].reserveCapacity(Int(file.length)) }
        while file.framePosition < file.length {
            try file.read(into: buffer)
            guard buffer.frameLength > 0, let data = buffer.floatChannelData else { break }
            for c in channels.indices { channels[c].append(contentsOf: UnsafeBufferPointer(start: data[c], count: Int(buffer.frameLength))) }
        }
        return Sound(channels: channels, sampleRate: format.sampleRate)
    }

    /// 32-bit float WAV, written beside the destination and moved into place at the end.
    public static func write(_ sound: Sound, to destination: URL) throws {
        let part = destination.deletingLastPathComponent().appendingPathComponent(".\(UUID().uuidString).wav")
        do {
            try fill(sound, into: part)
            if FileManager.default.fileExists(atPath: destination.path) {
                _ = try FileManager.default.replaceItemAt(destination, withItemAt: part)
            } else {
                try FileManager.default.moveItem(at: part, to: destination)
            }
        } catch {
            try? FileManager.default.removeItem(at: part)
            throw error
        }
    }

    private static func fill(_ sound: Sound, into url: URL) throws {
        let count = sound.channels.count
        guard let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: sound.sampleRate, channels: AVAudioChannelCount(count), interleaved: false),
              let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 1 << 16), let data = buffer.floatChannelData else {
            throw Failure.unreadable("Cannot write \(count) channels at \(sound.sampleRate) Hz")
        }
        let settings: [String: Any] = [
            AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: sound.sampleRate, AVNumberOfChannelsKey: count,
            AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true, AVLinearPCMIsBigEndianKey: false,
        ]
        let file = try AVAudioFile(forWriting: url, settings: settings, commonFormat: .pcmFormatFloat32, interleaved: false)
        var at = 0
        while at < sound.frames {
            let n = min(Int(buffer.frameCapacity), sound.frames - at)
            for c in 0..<count {
                sound.channels[c].withUnsafeBufferPointer { data[c].update(from: $0.baseAddress! + at, count: n) }
            }
            buffer.frameLength = AVAudioFrameCount(n)
            try file.write(from: buffer)
            at += n
        }
    }

    // MARK: - Inside

    /// The button Cancel of one call and whoever listens to it. No error may cross the C interface: it is kept, the work is stopped, and it is thrown after
    /// the call. Lives as long as the call that was given it; `press` may come from any thread.
    final class Listener: @unchecked Sendable {
        let core = jstretch_cancel_new()
        private let progress: Progress?
        private var thrown: Error?
        init(_ progress: Progress?) { self.progress = progress }
        deinit { jstretch_cancel_free(core) }
        func press() { jstretch_cancel_now(core) }
        var me: UnsafeMutableRawPointer { Unmanaged.passUnretained(self).toOpaque() }
        var call: (@convention(c) (UnsafeMutableRawPointer?, Double) -> Void)? {
            progress == nil ? nil : { user, done in Unmanaged<Listener>.fromOpaque(user!).takeUnretainedValue().told(done) }
        }
        private func told(_ done: Double) {
            guard thrown == nil else { return }
            do { try progress?(done) } catch {
                thrown = error
                press()
            }
        }
        func finish() throws { if let thrown { throw thrown } }
    }

    private static func check(_ status: jstretch_status) throws {
        if status == JSTRETCH_CANCELLED { throw CancellationError() }
        if status != JSTRETCH_OK {
            throw Failure.engine(code: Int(status.rawValue), message: String(cString: jstretch_status_text(status)))
        }
    }

    /// The engine keeps its thread busy, so it does not run on the threads of Swift concurrency. All of its threads work with the class of service of the
    /// one that calls it: a task of low priority gets its work done in the background.
    static func aside<T: Sendable>(_ work: @escaping @Sendable () throws -> T) async throws -> T {
        try Task.checkCancellation()
        let priority = Task.currentPriority
        let service: DispatchQoS.QoSClass = priority <= .background ? .background : priority <= .utility ? .utility : .userInitiated
        let value: T = try await withCheckedThrowingContinuation { continuation in
            DispatchQueue.global(qos: service).async { continuation.resume(with: Result(catching: work)) }
        }
        try Task.checkCancellation()
        return value
    }

    /// Pointers to the first samples of the channels, valid inside `body`.
    static func withPointers<R>(to channels: [[Float]], _ body: ([UnsafePointer<Float>?]) -> R) -> R {
        func next(_ i: Int, _ found: [UnsafePointer<Float>?]) -> R {
            i == channels.count ? body(found) : channels[i].withUnsafeBufferPointer { next(i + 1, found + [$0.baseAddress]) }
        }
        return next(0, [])
    }
}
