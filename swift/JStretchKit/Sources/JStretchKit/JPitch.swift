// The pitch of a voice, the Swift side of jStretch 2.0.0. This file may be used, changed and copied freely; the engine itself (JStretchCore) is
// closed freeware, see LICENSE.txt.
import Foundation
import JStretchCore

/// A recording of one voice that was looked at: its pitch, its notes, and plans that change them.
/// Times are seconds, pitches are cents (100 = a semitone).
public final class JPitch: @unchecked Sendable {              // the handle is only read after it was made
    /// One every 5 ms. `voiced` 0-1, `level` in dB.
    public struct Frame: Sendable { public var time, hz, voiced, level: Double }

    public struct Note: Sendable {
        public var start, end: Double
        /// Cents above A4 = 440 Hz.
        public var centre: Double
        /// Cents from the beginning to the end.
        public var drift: Double
        /// Cents to one side, and Hz.
        public var vibratoDepth, vibratoRate: Double
    }

    /// How the voice comes to a note and how it leaves.
    public enum Way: Sendable, Equatable {
        /// As it was sung, and where the leap has become another one as this singer sings such a leap.
        case natural
        /// With the shape and the speed it was sung with.
        case asSung
        /// At once.
        case steps
        case seconds(Double)
        fileprivate var core: Double {
            switch self {
            case .natural: JPITCH_NATURAL
            case .asSung: JPITCH_AS_SUNG
            case .steps: JPITCH_STEPS
            case .seconds(let s): max(0, s)
            }
        }
    }

    /// A note of an editor: a stretch of the source and what is changed in it. The list of them belongs to the editor; to cut, join, add or remove a note is
    /// a change of the list. They have to be in order and must not overlap.
    public struct HandNote: Sendable, Equatable {
        /// Seconds of the source.
        public var start, end: Double
        /// Cents, the whole note up or down.
        public var shift: Double
        /// How much of each stays, 0-4: 1 as sung, 0 none. `unrest` is the small rest; without it a voice sounds like plastic.
        public var drift = 1.0, vibrato = 1.0, unrest = 1.0
        public var wayIn = Way.natural, wayOut = Way.natural
        /// A vibrato that was not sung: cents to one side, 0-300 (0: none); Hz, 2-12 (0: as this singer's); seconds from the beginning of the note (nil: natural).
        public var addDepth = 0.0, addRate = 0.0
        public var addBegin: Double?
        /// Cents, 0 = the throat stays.
        public var formant = 0.0
        /// A note at which nothing is changed but the shift.
        public init(start: Double, end: Double, shift: Double = 0) { (self.start, self.end, self.shift) = (start, end, shift) }
        fileprivate var core: jpitch_hand_note {
            jpitch_hand_note(start: start, end: end, shift: shift, drift: drift, vibrato: vibrato, unrest: unrest, way_in: wayIn.core, way_out: wayOut.core,
                             add_depth: addDepth, add_rate: addRate, add_begin: addBegin ?? -1, formant: formant)
        }
    }

    /// The habits of a singer, for `Way.natural` and for added vibrato.
    public struct Manner: Sendable, Equatable {
        /// Seconds from 10 to 90 % of a leap of two semitones, and seconds more for every further one.
        public var way, wayMore: Double
        /// Hz, cents to one side, and seconds after the voice has come to a long note.
        public var vibratoRate, vibratoDepth, vibratoBegin: Double
        /// How many were heard.
        public var ways, vibratos: Int
    }

    /// The shorter way for notes just as they were found.
    public struct NoteEdit: Sendable {
        /// Index in `notes`.
        public var note: Int
        /// The new centre, cents above A4.
        public var centre: Double
        /// How much of them stays: 1 as sung, 0 none, 2 twice as much.
        public var drift, vibrato: Double
        /// Seconds: how long the way from and to the neighbours takes.
        public var transition: Double
        /// Cents, 0 = the throat stays.
        public var formant: Double
        public init(note: Int, centre: Double, drift: Double = 1, vibrato: Double = 1, transition: Double = 0.06, formant: Double = 0) {
            (self.note, self.centre, self.drift, self.vibrato, self.transition, self.formant) = (note, centre, drift, vibrato, transition, formant)
        }
    }

    /// Time of the source; straight lines between the points, the ends hold.
    public struct Point: Sendable {
        public var time, cents, formant: Double
        public init(time: Double, cents: Double, formant: Double = 0) { (self.time, self.cents, self.formant) = (time, cents, formant) }
    }
    /// Both must grow; the first and the last line go on.
    public struct TimePoint: Sendable {
        public var source, output: Double
        public init(source: Double, output: Double) { (self.source, self.output) = (source, output) }
    }
    public struct Gain: Sendable {
        public var time, db: Double
        public init(time: Double, db: Double) { (self.time, self.db) = (time, db) }
    }

    public let notes: [Note]
    public let sampleRate: Double
    fileprivate let channels: Int
    fileprivate let voice: OpaquePointer

    /// The version of the pitch engine inside the library.
    public static let version = String(cString: jpitch_version())

    /// Looks at the whole recording, 1-8 channels. Seconds for a song: not for the main thread, see `analysed`.
    public convenience init(_ sound: JStretch.Sound) throws { try self.init(sound, progress: nil) }
    /// `threads`: at most so many, 0 = all cores. `progress`: see `JStretch.Progress`.
    public convenience init(_ sound: JStretch.Sound, threads: Int = 0, progress: JStretch.Progress?) throws {
        try self.init(sound, threads: threads, listener: JStretch.Listener(progress))
    }
    private init(_ sound: JStretch.Sound, threads: Int, listener: JStretch.Listener) throws {
        guard sound.channels.allSatisfy({ $0.count == sound.frames }) else { throw JStretch.Failure.channelsDiffer }
        var made: OpaquePointer?
        var watch = jpitch_watch()
        jpitch_watch_init(&watch, UInt32(MemoryLayout<jpitch_watch>.size))
        (watch.threads, watch.cancel, watch.progress, watch.user) = (Int32(clamping: threads), listener.core, listener.call, listener.me)
        let status = JStretch.withPointers(to: sound.channels) {
            jpitch_analyse_with($0, Int32(sound.channels.count), Int64(sound.frames), 1, sound.sampleRate, &watch, &made)
        }
        do {
            try listener.finish()
            try JPitch.check(status)
        } catch {
            jpitch_voice_free(made)
            throw error
        }
        let handle = made!
        (voice, channels, sampleRate) = (handle, sound.channels.count, sound.sampleRate)
        notes = JPitch.list(jpitch_note()) { jpitch_notes(handle, $0, $1) }
            .map { Note(start: $0.start, end: $0.end, centre: $0.centre, drift: $0.drift, vibratoDepth: $0.vibrato_depth, vibratoRate: $0.vibrato_rate) }
    }
    deinit { jpitch_voice_free(voice) }

    /// The same without blocking the caller.
    public static func analysed(_ sound: JStretch.Sound) async throws -> JPitch { try await analysed(sound, progress: nil) }
    /// A cancelled task stops the work within a fraction of a second and throws `CancellationError`. `progress` is called by the thread that works.
    public static func analysed(_ sound: JStretch.Sound, threads: Int = 0, progress: (@Sendable (Double) throws -> Void)?) async throws -> JPitch {
        let listener = JStretch.Listener(progress)
        return try await withTaskCancellationHandler {
            try await JStretch.aside { try JPitch(sound, threads: threads, listener: listener) }
        } onCancel: {
            listener.press()
        }
    }

    /// The pitch as it was sung.
    public func track() -> [Frame] {
        JPitch.list(jpitch_frame()) { jpitch_track(voice, $0, $1) }.map { Frame(time: $0.time, hz: $0.hz, voiced: $0.voiced, level: $0.level) }
    }

    /// The middles of all periods, samples of the source.
    public func marks() -> [Double] { JPitch.list(0.0) { jpitch_marks(voice, $0, $1) } }

    /// The habits of the singer of this recording.
    public func manner() -> Manner {
        var m = jpitch_manner()
        _ = jpitch_manner_of(voice, &m)
        return Manner(way: m.way, wayMore: m.way_more, vibratoRate: m.vibrato_rate, vibratoDepth: m.vibrato_depth, vibratoBegin: m.vibrato_begin, ways: Int(m.ways), vibratos: Int(m.vibratos))
    }

    /// How the voice sings from start to end (seconds). Nil: there is no voice in it.
    public func describe(from start: Double, to end: Double) throws -> Note? {
        var n = jpitch_note()
        let status = jpitch_describe(voice, start, end, &n)
        if status == JPITCH_BAD_EDIT { return nil }
        try JPitch.check(status)
        return Note(start: n.start, end: n.end, centre: n.centre, drift: n.drift, vibratoDepth: n.vibrato_depth, vibratoRate: n.vibrato_rate)
    }

    /// The list an editor begins with: all notes that were found, nothing changed.
    public func hand() -> [HandNote] { notes.map { HandNote(start: $0.start, end: $0.end) } }

    /// The whole list of the editor as a pitch curve. `manner`: nil = as heard in this recording.
    public func handCurve(_ notes: [HandNote], manner: Manner? = nil) throws -> [Point] {
        let list = notes.map(\.core)
        let habits = manner.map {
            [jpitch_manner(way: $0.way, way_more: $0.wayMore, vibrato_rate: $0.vibratoRate, vibrato_depth: $0.vibratoDepth, vibrato_begin: $0.vibratoBegin,
                           ways: Int32(clamping: $0.ways), vibratos: Int32(clamping: $0.vibratos))]
        }
        guard jpitch_hand_curve(voice, list, Int64(list.count), habits, nil, 0) >= 0 else { throw JPitch.failure(JPITCH_BAD_ARGUMENT) }
        return JPitch.list(jpitch_point()) { jpitch_hand_curve(voice, list, Int64(list.count), habits, $0, $1) }.map { Point(time: $0.time, cents: $0.cents, formant: $0.formant) }
    }

    /// The semitone next to `cents`, or the note with this MIDI number (69 = A4), in cents above A4 = 440 Hz. `reference`: the tuning of the song, cents from 440 Hz.
    public static func snap(_ cents: Double, reference: Double = 0, note: Int? = nil) -> Double { jpitch_snap(cents, reference, Int32(clamping: note ?? -1)) }

    /// The shorter way: edited notes as a pitch curve. Notes that are not in the list stay as they were sung.
    public func curve(_ edits: [NoteEdit]) throws -> [Point] {
        let list = edits.map { jpitch_note_edit(note: Int32(clamping: $0.note), centre: $0.centre, drift: $0.drift, vibrato: $0.vibrato, transition: $0.transition, formant: $0.formant) }
        guard jpitch_note_curve(voice, list, Int64(list.count), nil, 0) >= 0 else { throw JPitch.failure(JPITCH_BAD_ARGUMENT) }
        return JPitch.list(jpitch_point()) { jpitch_note_curve(voice, list, Int64(list.count), $0, $1) }.map { Point(time: $0.time, cents: $0.cents, formant: $0.formant) }
    }

    /// The result of some edits; an empty list changes nothing.
    public func plan(pitch: [Point] = [], time: [TimePoint] = [], gain: [Gain] = []) throws -> Plan {
        let points = pitch.map { jpitch_point(time: $0.time, cents: $0.cents, formant: $0.formant) }
        let times = time.map { jpitch_time(source: $0.source, output: $0.output) }, gains = gain.map { jpitch_gain(time: $0.time, db: $0.db) }
        var made: OpaquePointer?
        try JPitch.check(jpitch_plan_new(voice, points, Int64(points.count), times, Int64(times.count), gains, Int64(gains.count), &made))
        return Plan(self, made!)
    }

    /// Any number of threads may render from it at the same time.
    public final class Plan: @unchecked Sendable {
        public let frames: Int
        private let source: JPitch                              // is freed after the plan
        private let plan: OpaquePointer
        fileprivate init(_ source: JPitch, _ plan: OpaquePointer) { (self.source, self.plan, frames) = (source, plan, Int(jpitch_output_frames(plan))) }
        deinit { jpitch_plan_free(plan) }

        /// The whole result or a piece of it. Uses all cores unless `threads` is 1.
        public func render(_ piece: Range<Int>? = nil, threads: Int = 0) throws -> JStretch.Sound {
            let piece = piece ?? 0..<frames, n = piece.count
            var status = JPITCH_OK
            let joined = [Float](unsafeUninitializedCapacity: max(1, n * source.channels)) { out, count in
                let targets = (0..<source.channels).map { out.baseAddress! + $0 * n } as [UnsafeMutablePointer<Float>?]
                status = n == 0 ? JPITCH_OK : jpitch_render(plan, Int64(piece.lowerBound), Int64(piece.upperBound), targets, 1, Int32(threads))
                count = status == JPITCH_OK ? n * source.channels : 0
            }
            try JPitch.check(status)
            return JStretch.Sound(channels: (0..<source.channels).map { Array(joined[$0 * n..<($0 + 1) * n]) }, sampleRate: source.sampleRate)
        }

        /// The only piece of this result that differs from the result of `before`, nil if there is none. An editor renders just this one.
        public func changed(since before: Plan) throws -> Range<Int>? {
            var from: Int64 = 0, to: Int64 = 0
            let answer = jpitch_plan_changed(before.plan, plan, &from, &to)
            guard answer >= 0 else { throw JPitch.failure(JPITCH_BAD_ARGUMENT) }
            return answer == 0 ? nil : Int(from)..<Int(to)
        }
    }

    // MARK: - Inside

    fileprivate static func failure(_ s: jpitch_status) -> JStretch.Failure { .engine(code: Int(s.rawValue), message: String(cString: jpitch_status_text(s))) }
    fileprivate static func check(_ s: jpitch_status) throws {
        if s == JPITCH_CANCELLED { throw CancellationError() }
        if s != JPITCH_OK { throw failure(s) }
    }
    /// Asks how many there are, then takes them.
    private static func list<T>(_ empty: T, _ get: (UnsafeMutablePointer<T>?, Int64) -> Int64) -> [T] {
        var all = [T](repeating: empty, count: Int(get(nil, 0)))
        _ = get(&all, Int64(all.count))
        return all
    }
}
