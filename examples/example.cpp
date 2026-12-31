// The same with vectors and exceptions.
#include "jpitch.hpp"
#include "jstretch.hpp"
#include <cmath>
#include <iostream>

int main() {
    const int rate = 48000;
    std::vector<float> sound(2 * 2 * rate);                     // two seconds, interleaved stereo
    for (size_t i = 0; i < sound.size(); i++) sound[i] = float(0.3 * std::sin(6.283185307179586 * 220 * double(i / 2) / rate));
    try {
        const jstretch::Result r = jstretch::stretch(sound, 2, rate, 0.8);
        std::cout << "jStretch " << jstretch_version() << ": " << sound.size() / 2 << " frames became " << r.samples.size() / 2 << "\n";
        // Automatic without the drum mode; strokes ring half as recorded, half with the music. What was played where?
        jstretch::Options wish;
        wish.without({jstretch::Mode::drums}).drumRing = 0.5f;
        for (const jstretch::Passage& p : jstretch::stretch(sound, 2, rate, 1.5, wish).passages) std::cout << "mode " << int(p.mode) << " from " << p.from << " to " << p.to << "\n";
        // Four semitones up, the length stays, the colour of a voice stays too. An exception in `progress` would stop the work.
        wish = jstretch::Options();
        wish.semitones(4).formants = jstretch::Formants::keep;
        double done = 0;
        wish.progress = [&done](double part) { done = part; };
        std::cout << "a second result of " << jstretch::stretch(sound, 2, rate, 1, wish).samples.size() / 2 << " frames, " << 100 * done << " % done\n";
        jstretch::stretch(sound, 2, rate, 25);                  // too much
    } catch (const jstretch::Error& e) { std::cout << "as expected: " << e.what() << "\n"; }

    // The pitch of a voice: a row of partials 30 cents too high is pulled down to A3.
    for (size_t i = 0; i < sound.size(); i++) {
        const double t = double(i / 2) / rate, f = 220 * std::pow(2, 30 / 1200.0);
        sound[i] = 0;
        for (int k = 1; k < 12; k++) sound[i] += float(0.1 / k * std::sin(6.283185307179586 * k * f * t + k * k));
    }
    const jpitch::Voice voice(sound.data(), 2 * rate, 2, rate);
    const std::vector<jpitch::Note> notes = voice.notes();
    std::cout << "notes: " << notes.size() << ", the first one at " << (notes.empty() ? 0 : notes[0].centre) << " cents from A4\n";
    if (notes.empty()) return 1;
    std::vector<jpitch::HandNote> list = voice.hand();          // the list of an editor, nothing changed yet
    jpitch::Edits edits;
    const jpitch::Plan before(voice, edits);
    list[0].shift = jpitch::snap(notes[0].centre) - notes[0].centre;
    edits.pitch = voice.handCurve(list);
    const jpitch::Plan after(voice, edits);
    std::vector<float> tuned = before.render();                 // what the editor is playing
    const jpitch::Piece piece = after.changedSince(before);     // only this has to be made again
    if (!piece.empty()) after.render(piece.from, piece.to, tuned.data() + 2 * piece.from);
    std::cout << "tuned; " << (tuned == after.render() ? "the patched sound is the whole one" : "WRONG") << "\n";
}
