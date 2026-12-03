// Offline checks: bank, engine, processor state, plus screenshots and audio renders.
//   OpTest                      run the checks
//   OpTest --render <dir>       also write example WAVs
//   OpTest --screenshots <dir>  also write PNGs of the editor
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <functional>
#include <cstdio>
#include <ctime>

static double chRms (const juce::AudioBuffer<float>& b, int ch)
{
    double e = 0;
    for (int i = 0; i < b.getNumSamples(); ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return std::sqrt (e / juce::jmax (1, b.getNumSamples()));
}

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::printf ("FAIL: %s\n", msg); } else std::printf ("ok:   %s\n", msg); } while (0)

static bool finiteBuf (const juce::AudioBuffer<float>& b, float& peak, double& rms)
{
    peak = 0; rms = 0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (ch, i);
            if (! std::isfinite (v)) return false;
            peak = juce::jmax (peak, std::abs (v));
            rms += v * v;
        }
    rms = std::sqrt (rms / juce::jmax (1, b.getNumSamples() * b.getNumChannels()));
    return true;
}

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    juce::WavAudioFormat wav;
    if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (16)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static void waitIdle (OpProcessor& p)
{
    for (int i = 0; i < 600 && p.busy(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
}

static juce::AudioBuffer<float> runProcessor (OpProcessor& p, double seconds, double rate = 48000.0,
                                              std::function<float (int, int)> input = nullptr)
{
    const int block = 480;
    const int total = (int) (seconds * rate);
    const int nout = p.getTotalNumOutputChannels(), nio = juce::jmax (nout, p.getTotalNumInputChannels());
    juce::AudioBuffer<float> out (nout, total), io (nio, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        io.clear();
        if (input != nullptr)
            for (int ch = 0; ch < p.getTotalNumInputChannels(); ++ch)
                for (int i = 0; i < block; ++i) io.setSample (ch, i, input (ch, pos + i));
        p.processBlock (io, midi);
        const int n = juce::jmin (block, total - pos);
        for (int ch = 0; ch < nout; ++ch) out.copyFrom (ch, pos, io, ch, 0, n);
        if ((pos / block) % 20 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    return out;
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);     // a crash on a build machine still shows how far it got
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (argv[i]);
    juce::File renderDir, shotDir;
    if (args.indexOf ("--render") >= 0) renderDir = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--render") + 1]);
    if (args.indexOf ("--screenshots") >= 0) shotDir = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--screenshots") + 1]);
    if (renderDir != juce::File()) renderDir.createDirectory();
    if (shotDir != juce::File()) shotDir.createDirectory();

    // --state <file>: a small fixed session as base64 (what the plug-in gives its host), for host tests.
    // Play area: three sounds. Reels: 1 = two sounds on the left, 2 = one on the right.
    // Timeline (1 minute): reel 1 from 0 to 10 s, reel 2 from 20 to 30 s.
    if (args.indexOf ("--state") >= 0)
    {
        OpProcessor p;
        waitIdle (p);
        const float left = OP_SPATIAL ? 0.25f : 0.1f, right = OP_SPATIAL ? 0.75f : 0.95f;
        const float up = OP_SPATIAL ? space::kHorizonY : 0.9f;
        Model m;
        auto item = [&] (int cell, float x, float y) { Item i; i.id = m.nextId++; i.cell = cell; i.x = x; i.y = y; i.d = 0.3f; return i; };
        m.mix = { item (9, 0.2f, OP_SPATIAL ? 0.4f : 0.9f), item (20, 0.8f, OP_SPATIAL ? 0.5f : 0.6f), item (36, 0.5f, 0.5f) };
        m.mix[2].s = 0.2f; m.mix[2].e = 0.6f;
        Snapshot a; a.id = m.nextId++; a.colour = 0; a.items = { item (9, left, up), item (20, left + 0.04f, up) };
        Snapshot b; b.id = m.nextId++; b.colour = 1; b.items = { item (36, right, up) };
        m.snaps = { a, b };
        m.minutes = 1.0f;
        Segment s1; s1.id = m.nextId++; s1.start = 0.0f; s1.len = 10.0f / 60.0f; s1.snap = a;
        Segment s2; s2.id = m.nextId++; s2.start = 20.0f / 60.0f; s2.len = 10.0f / 60.0f; s2.snap = b;
        m.segs = { s1, s2 };
        p.setModel (m);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--state") + 1]);
        f.replaceWithText (juce::Base64::toBase64 (state.getData(), state.getSize()));
        std::printf ("state written: %d bytes\n", (int) state.getSize());
        return 0;
    }

   #if OP_SPATIAL
    // --bench <out.wav> [order 1-7]: twelve moving sounds (every motion but the flock, at 4x speed, some
    // near the head) on a 64 channel bus, 10 s in 512 sample blocks at 48 kHz. Prints how much of one
    // core the processing took and writes the 64 channels (32-bit float).
    if (args.indexOf ("--bench") >= 0)
    {
        OpProcessor p;
        waitIdle (p);
        auto l = p.getBusesLayout();
        l.getChannelSet (false, 0) = juce::AudioChannelSet::ambisonic (7);
        p.setBusesLayout (l);
        if (const int o = args[args.indexOf ("--bench") + 2].getIntValue(); o >= 1 && o <= 7)
            if (auto* prm = p.params.getParameter ("order")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (o - 1)));
        if (auto* prm = p.params.getParameter ("mspeed")) prm->setValueNotifyingHost (prm->convertTo0to1 (4.0f));
        Model m;
        const int motions[] = { motion::Orbit, motion::Swing, motion::Rise, motion::Drift, motion::Spiral, motion::Figure8,
                                motion::Arc, motion::Approach, motion::Hop, motion::Flutter, motion::Lorenz, motion::Orbit };
        for (int k = 0; k < 12; ++k)
        {
            Item i; i.id = m.nextId++; i.cell = (k * 5 + 3) % bank::kCells;
            i.x = (float) k / 12.0f; i.y = 0.3f + 0.04f * (float) k; i.d = k % 3 == 0 ? 0.05f : 0.35f;
            i.motion = motions[k]; i.mrate = 2.0f + 0.15f * (float) k; i.mseed = (float) k / 12.0f;
            m.mix.push_back (i);
        }
        p.setModel (m);
        waitIdle (p);
        const double rate = 48000.0; const int block = 512, total = (int) (10.0 * rate) / block * block;
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        const int nch = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> all (nch, total), io (juce::jmax (2, nch), block);
        juce::MidiBuffer midi;
        double busy = 0;
        for (int pos = 0; pos < total; pos += block)
        {
            io.clear();
            const auto t0 = std::clock();   // processor time: fair on a busy machine
            p.processBlock (io, midi);
            busy += 1000.0 * (double) (std::clock() - t0) / CLOCKS_PER_SEC;
            for (int c = 0; c < nch; ++c) all.copyFrom (c, pos, io, c, 0, block);
        }
        const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--bench") + 1]);
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
        if (auto w = juce::WavAudioFormat().createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (nch).withBitsPerSample (32)))
            w->writeFromAudioSampleBuffer (all, 0, total);
        std::printf ("bench: %d channels, order %d, processing %.2f %% of one core\n", nch, p.ambisonicOrder(), busy / 10000.0 * 100.0);
        return 0;
    }
   #endif

    // 1. bank
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        CellArray cells;
        bool allOk = true;
        for (int c = 0; c < bank::kCells; ++c)
        {
            cells[(size_t) c] = bank::makeBuiltin (c, 0);
            float pk; double rms;
            if (cells[(size_t) c] == nullptr || ! finiteBuf (cells[(size_t) c]->audio, pk, rms) || pk < 0.01f || pk > 1.0f)
            {
                allOk = false;
                std::printf ("  cell %d bad (peak %f)\n", c, cells[(size_t) c] ? pk : -1.0f);
            }
        }
        std::printf ("  bank built in %.0f ms\n", juce::Time::getMillisecondCounterHiRes() - t0);
        CHECK (allOk, "all 64 built-in loops are finite and audible");

        auto a = bank::makeBuiltin (5, 0), b = bank::makeBuiltin (5, 0), c = bank::makeBuiltin (5, 9);
        bool same = a->audio.getNumSamples() == b->audio.getNumSamples();
        for (int i = 0; same && i < a->audio.getNumSamples(); i += 97) same = a->audio.getSample (0, i) == b->audio.getSample (0, i);
        CHECK (same, "built-in loops are deterministic");
        bool differs = false;
        for (int i = 0; i < juce::jmin (a->audio.getNumSamples(), c->audio.getNumSamples()); i += 97) differs |= a->audio.getSample (0, i) != c->audio.getSample (0, i);
        CHECK (differs, "a new seed re-skips the loop");

        if (renderDir != juce::File())
            for (int c2 = 0; c2 < bank::kCells; c2 += 9)
                writeWav (renderDir.getChildFile ("cell" + juce::String (c2).paddedLeft ('0', 2) + "-" + bank::familyName (c2 / 8) + ".wav"),
                          cells[(size_t) c2]->audio, bank::kRate);

        // 2. engine: a mix and a timeline
        Model m;
        const int picks[] = { 2, 13, 27, 36, 50, 61 };
        for (int k = 0; k < 6; ++k)
        {
            Item i; i.id = m.nextId++; i.cell = picks[k]; i.x = k / 5.0f; i.y = 0.6f + 0.06f * k;
            if (k == 3) { i.s = 0.2f; i.e = 0.24f; }
            if (k == 4) i.effect = fx::FadeIn;
            m.mix.push_back (i);
        }
        Engine e;
        e.prepare (48000);
        std::vector<VoiceSpec> vs (Engine::kMaxSpecs);
        juce::AudioBuffer<float> out (2, 48000 * 12);
        out.clear();
        for (int pos = 0; pos < out.getNumSamples(); pos += 256)
        {
            const int ns = Engine::buildMix (m, cells, pos / 48000.0, vs.data(), (int) vs.size());
            e.process (out.getWritePointer (0, pos), out.getWritePointer (1, pos), juce::jmin (256, out.getNumSamples() - pos), vs.data(), ns);
        }
        float pk; double rms;
        CHECK (finiteBuf (out, pk, rms) && rms > 0.02, "mix renders sound");
        std::printf ("  mix peak %.3f rms %.3f\n", pk, rms);
        if (renderDir != juce::File()) writeWav (renderDir.getChildFile ("mix.wav"), out, 48000);

        // freeze: the voice turns into a held spectrum - steady, finite, as loud as the sound
        {
            Model fm;
            Item i; i.id = 1; i.cell = 2; i.x = 0.5f; i.y = 0.8f; i.effect = fx::Freeze; i.fzSlide = 0.0f;
            fm.mix.push_back (i);
            Engine fe;
            fe.prepare (48000);
            juce::AudioBuffer<float> fo (2, 48000 * 6);
            fo.clear();
            for (int pos = 0; pos < fo.getNumSamples(); pos += 256)
            {
                const int n = juce::jmin (256, fo.getNumSamples() - pos);
                const int nsp = Engine::buildMix (fm, cells, pos / 48000.0, vs.data(), (int) vs.size());
                fe.process (fo.getWritePointer (0, pos), fo.getWritePointer (1, pos), n, vs.data(), nsp);
            }
            float fpk; double frms;
            const bool fin = finiteBuf (fo, fpk, frms);
            // steadiness: the level of 0.25 s windows in the last 3 s varies little
            double lo = 1e9, hi = 0;
            for (int w = 0; w < 12; ++w)
            {
                double e = 0;
                for (int k = 0; k < 12000; ++k) { const float v = fo.getSample (0, 48000 * 3 + w * 12000 + k); e += v * v; }
                e = std::sqrt (e / 12000); lo = std::min (lo, e); hi = std::max (hi, e);
            }
            std::printf ("  freeze: peak %.3f rms %.4f, window rms %.4f .. %.4f\n", fpk, frms, lo, hi);
            CHECK (fin && frms > 0.005 && fpk < 1.5f, "freeze makes a finite, audible held sound");
            CHECK (hi < 2.5 * lo, "the frozen sound is steady");
            if (renderDir != juce::File()) writeWav (renderDir.getChildFile ("freeze.wav"), fo, 48000);
            // scan mode: moves through the held stretch, so it is not steady like the matrix, but held and audible
            fm.mix[0].fzMode = 1; fm.mix[0].fzScan = 0.84f;
            Engine se2; se2.prepare (48000);
            juce::AudioBuffer<float> so (2, 48000 * 6); so.clear();
            for (int pos = 0; pos < so.getNumSamples(); pos += 256)
            {
                const int n = juce::jmin (256, so.getNumSamples() - pos);
                const int nsp = Engine::buildMix (fm, cells, pos / 48000.0, vs.data(), (int) vs.size());
                se2.process (so.getWritePointer (0, pos), so.getWritePointer (1, pos), n, vs.data(), nsp);
            }
            float spk; double srms;
            CHECK (finiteBuf (so, spk, srms) && srms > 0.005 && spk < 1.5f, "freeze scan mode plays the held stretch");
            if (renderDir != juce::File()) writeWav (renderDir.getChildFile ("freeze-scan.wav"), so, 48000);
        }

        // solo silences the others
        Model solo = m;
        solo.mix[1].effect = fx::Solo;
        const int ns = Engine::buildMix (solo, cells, 0.0, vs.data(), (int) vs.size());
        int audible = 0;
        for (int k = 0; k < ns; ++k) audible += vs[(size_t) k].gain > 0;
        CHECK (audible == 1, "solo leaves one sound audible");

        // timeline
        Model tm = m;
        Snapshot s1; s1.id = tm.nextId++; s1.items = m.mix;
        Snapshot s2; s2.id = tm.nextId++; s2.items = { m.mix[0], m.mix[3] };
        tm.minutes = 1.0f;
        Segment g1; g1.id = tm.nextId++; g1.start = 0.0f; g1.len = 0.1f; g1.snap = s1;
        Segment g2; g2.id = tm.nextId++; g2.start = 0.1f; g2.len = 0.1f; g2.snap = s2;
        tm.segs = { g1, g2 };
        CHECK (Engine::buildTimeline (tm, cells, 3.0, vs.data(), 256) == 6, "timeline plays segment 1 at 3 s");
        CHECK (Engine::buildTimeline (tm, cells, 8.0, vs.data(), 256) == 2, "timeline plays segment 2 at 8 s");
        CHECK (Engine::buildTimeline (tm, cells, 30.0, vs.data(), 256) == 0, "timeline is silent at 30 s");

        // glides: segment 2 morphs from segment 1 over half its length (3 s)
        {
            Model gm = tm;
            gm.segs[1].morph = 0.5f;
            gm.segs[1].snap.items[0].x = 1.0f - gm.segs[1].snap.items[0].x;
            gm.segs[1].snap.items[0].s = 0.5f;
            gm.link();
            CHECK (gm.segs[1].from == 0 && gm.segs[0].handedOn, "segment 2 glides from segment 1");
            CHECK (gm.segs[1].match[0] == 0 && gm.segs[1].match[1] == 3, "glide finds the same sounds");
            CHECK (gm.segs[1].vid[0] == gm.segs[0].vid[0], "a sound that carries on keeps its voice");
            const int a = Engine::buildTimeline (gm, cells, 7.5, vs.data(), 256);
            CHECK (a == 6, "half way through the glide: 2 sounds move, 4 fade out");
            float pan0 = -1, gainOut = -1;
            for (int k = 0; k < a; ++k)
            {
                if (vs[(size_t) k].id == gm.segs[0].vid[0]) pan0 = vs[(size_t) k].pan;
                if (vs[(size_t) k].id == gm.segs[0].vid[1]) gainOut = vs[(size_t) k].gain;
            }
           #if ! OP_SPATIAL
            const float x0 = tm.segs[0].snap.items[0].x;
            CHECK (std::abs (pan0 - 0.5f * (x0 + (1.0f - x0))) < 0.02f, "a gliding sound is half way across");
            CHECK (gainOut > 0.0f && gainOut < volumeGain (tm.segs[0].snap.items[1].y) * 0.6f, "a sound that is not in the next scene fades");
           #else
            juce::ignoreUnused (pan0, gainOut);
           #endif
            CHECK (Engine::buildTimeline (gm, cells, 9.5, vs.data(), 256) == 2, "after the glide only the new scene plays");
            CHECK (Engine::buildTimeline (gm, cells, 5.9, vs.data(), 256) == 6, "before the glide the old scene plays");
            const auto gb = Model::fromTree (gm.toTree());
            CHECK (std::abs (gb.segs[1].morph - 0.5f) < 1e-4f && gb.segs[1].from == 0, "glides survive save / load");
            // a glide with nothing before it fades in
            Model fm = tm;
            fm.segs.erase (fm.segs.begin());
            fm.segs[0].morph = 0.5f;
            fm.link();
            const int f = Engine::buildTimeline (fm, cells, 6.3, vs.data(), 256);
            CHECK (f == 2 && vs[0].gain < 0.1f * volumeGain (fm.segs[0].snap.items[0].y) + 0.01f, "a glide from nothing fades in");
        }

        // a 30 minute piece: a segment near the end still plays
        {
            Model lm = tm;
            lm.minutes = 30.0f;
            lm.segs[1].start = 29.0f / 30.0f; lm.segs[1].len = 0.5f / 30.0f;
            const auto lb = Model::fromTree (lm.toTree());
            CHECK (std::abs (lb.minutes - 30.0f) < 1e-4f, "30 minutes survive save / load");
            CHECK (Engine::buildTimeline (lb, cells, 29.0 * 60 + 10, vs.data(), 256) == 2, "timeline plays a segment at 29:10");
        }

       #if OP_SPATIAL
        // Ambisonics: one sound to the left, one overhead, encoded at 3rd order
        {
            auto encode = [&] (float x, float y, float d, int order, int nch) {
                Model sm;
                Item i; i.id = 1; i.cell = 9; i.x = x; i.y = y; i.d = d;
                sm.mix.push_back (i);
                Engine se;
                se.prepare (48000);
                juce::AudioBuffer<float> ab (nch, 48000 * 2);
                ab.clear();
                for (int pos = 0; pos < ab.getNumSamples(); pos += 256)
                {
                    const int n = juce::jmin (256, ab.getNumSamples() - pos);
                    const int nsp = Engine::buildMix (sm, cells, pos / 48000.0, vs.data(), (int) vs.size());
                    float* ptrs[ambi::kCh];
                    for (int c = 0; c < nch; ++c) ptrs[c] = ab.getWritePointer (c, pos);
                    se.process (Engine::Output { ptrs, nch, order }, n, vs.data(), nsp);
                }
                return ab;
            };
            const auto left = encode (0.25f, space::kHorizonY, 0.9f, 3, 16);   // far: nearly a point
            const double W = chRms (left, 0), Y = chRms (left, 1), Z = chRms (left, 2), X = chRms (left, 3);
            std::printf ("  left: W %.3f Y %.3f Z %.3f X %.3f\n", W, Y, Z, X);
            CHECK (W > 0.005 && Y > 0.85 * W && Z < 0.05 * W && X < 0.2 * W, "a sound on the left encodes to +Y");
            const auto up = encode (0.5f, 1.0f, 0.9f, 3, 16);
            const double W2 = chRms (up, 0), Z2 = chRms (up, 2), Y2 = chRms (up, 1);
            CHECK (Z2 > 0.9 * W2 && Y2 < 0.1 * W2, "a sound overhead encodes to +Z");
            const auto hi = encode (0.4f, 0.5f, 0.5f, 7, 64);
            double hiE = 0; for (int c = 49; c < 64; ++c) hiE += chRms (hi, c);
            CHECK (hiE > 0.001, "7th order fills all 64 channels");
            const auto lo = encode (0.4f, 0.5f, 0.5f, 1, 16);
            double loE = 0; for (int c = 4; c < 16; ++c) loE += chRms (lo, c);
            CHECK (loE == 0.0, "1st order leaves the higher channels silent");
            const auto nearS = encode (0.25f, space::kHorizonY, 0.05f, 3, 16), farS = encode (0.25f, space::kHorizonY, 0.95f, 3, 16);
            CHECK (chRms (nearS, 0) > 4.0 * chRms (farS, 0), "near sounds are louder than far ones");
            if (renderDir != juce::File())
            {
                juce::AudioBuffer<float> st (2, left.getNumSamples());
                for (int i = 0; i < st.getNumSamples(); ++i)
                {
                    st.setSample (0, i, 0.7f * (left.getSample (0, i) + left.getSample (1, i)));
                    st.setSample (1, i, 0.7f * (left.getSample (0, i) - left.getSample (1, i)));
                }
                writeWav (renderDir.getChildFile ("sphere-left-preview.wav"), st, 48000);
            }
            // motions move the sound
            Item o; o.id = 3; o.x = 0.5f; o.y = 0.5f; o.motion = motion::Orbit;
            float x0, y0, x1, y1;
            space::moved (o, 0.0, x0, y0);
            space::moved (o, 6.0, x1, y1);
            CHECK (std::abs (x1 - x0) > 0.2f, "orbit turns the sound round you");

            // every motion starts where the sound is, and moves
            bool startsInPlace = true, allMove = true;
            for (int mo = 0; mo < motion::Count; ++mo)
            {
                if (mo == motion::Boids) continue;
                Item it; it.id = 7; it.x = 0.4f; it.y = 0.4f; it.d = 0.5f; it.motion = mo; it.mseed = 0.3f;
                float ax, ay, ad, bx, by, bd;
                space::moved (it, 0.0, ax, ay, ad);
                startsInPlace &= std::abs (ax - 0.4f) < 1e-3f && std::abs (ay - 0.4f) < 1e-3f && std::abs (ad - 0.5f) < 1e-3f;
                float maxMove = 0;
                for (double tt = 0.5; tt < 20.0; tt += 0.5)
                {
                    space::moved (it, tt, bx, by, bd);
                    maxMove = std::max (maxMove, std::abs (bx - ax) + std::abs (by - ay) + std::abs (bd - ad));
                }
                if (maxMove < 0.01f) { allMove = false; std::printf ("  motion %d does not move\n", mo); }
            }
            CHECK (startsInPlace, "every motion starts where the sound was put");
            CHECK (allMove, "every motion moves the sound");
            // two sounds with the same motion put on at different times do not move as one
            Item a1; a1.id = 1; a1.x = 0.5f; a1.motion = motion::Swing; a1.mseed = 0.2f; a1.motionStart = 0;
            Item a2 = a1; a2.id = 2; a2.mseed = 0.8f; a2.motionStart = 3.0;
            float p1, q1, p2, q2;
            space::moved (a1, 5.0 - a1.motionStart, p1, q1);
            space::moved (a2, 5.0 - a2.motionStart, p2, q2);
            CHECK (std::abs (p1 - p2) > 0.01f, "each sound runs its own motion");
            // the flock: birds move, and stay together
            Flock fl;
            Model fm;
            for (int k = 0; k < 6; ++k) { Item it; it.id = 50 + k; it.x = 0.3f + 0.05f * k; it.y = 0.5f; it.d = 0.4f; it.motion = motion::Boids; fm.mix.push_back (it); }
            for (int k = 0; k < 400; ++k) Engine::feedFlock (fl, fm, false, 0, 0.05f, SpaceParams {});
            float spreadX = 0, moved = 0;
            for (auto& it : fm.mix)
                if (auto* b = fl.find (it.id))
                {
                    float dx = b->x - 0.425f; dx -= std::round (dx);
                    spreadX = std::max (spreadX, std::abs (dx));
                    float hx = b->x - it.x; hx -= std::round (hx);
                    moved += std::abs (hx) + std::abs (b->y - it.y);
                }
            CHECK (moved > 0.02f && spreadX < 0.45f, "boids fly, and keep together");
            // distance settings: a steeper rolloff makes far sounds quieter
            SpaceParams soft, steep; soft.rolloff = 0.1f; steep.rolloff = 0.9f;
            CHECK (space::distanceGain (0.7f, steep) < 0.5f * space::distanceGain (0.7f, soft), "rolloff sets how fast the level falls");
            // snapshots keep the global settings
            Model sm2; Snapshot sn; sn.id = 1; sn.hasSpace = true; sn.space.mspeed = 2.5f; sn.space.yaw = 0.7f; sn.space.blur = 0.4f;
            Item si; si.id = 2; si.motion = motion::Lorenz; si.mrate = 1.7f; sn.items.push_back (si);
            sm2.snaps.push_back (sn);
            const auto sb = Model::fromTree (sm2.toTree());
            CHECK (sb.snaps.size() == 1 && sb.snaps[0].hasSpace && std::abs (sb.snaps[0].space.mspeed - 2.5f) < 1e-4f
                   && std::abs (sb.snaps[0].space.yaw - 0.7f) < 1e-4f && sb.snaps[0].items[0].motion == motion::Lorenz
                   && std::abs (sb.snaps[0].items[0].mrate - 1.7f) < 1e-4f, "snapshots keep motions, speeds and the global settings");
            // scene turn: a quarter turn moves a sound from the front to the left
            float taz = 0.0f, tel = 0.0f; SpaceParams rot; rot.yaw = space::kPi * 0.5f;
            space::rotate (taz, tel, rot);
            CHECK (std::abs (taz - space::kPi * 0.5f) < 1e-3f, "scene turn rotates the sound field");
        }
       #endif

        // 3. model round trip
        const auto back = Model::fromTree (tm.toTree());
        CHECK (back.segs.size() == 2 && back.segs[1].snap.items.size() == 2 && back.mix.size() == 6
               && std::abs (back.mix[3].e - 0.24f) < 1e-6f && back.mix[4].effect == fx::FadeIn, "model survives save / load");

        // 4. CD-skip on a sine: output length and finiteness
        juce::AudioBuffer<float> sine (2, 44100 * 4);
        for (int i = 0; i < sine.getNumSamples(); ++i) { const float v = std::sin (i * 0.05f) * 0.5f; sine.setSample (0, i, v); sine.setSample (1, i, v); }
        juce::AudioBuffer<float> sk;
        bank::cdSkip (sine, sk, 44100, 2.0, 0.9f, 3);
        CHECK (sk.getNumSamples() == 88200 && finiteBuf (sk, pk, rms) && rms > 0.05, "cdSkip makes a full loop");
    }

    // 5. the processor
    {
        OpProcessor p;
        waitIdle (p);
       #if OP_SPATIAL
        {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::stereo());
            l.outputBuses.add (juce::AudioChannelSet::ambisonic (3));
            CHECK (p.setBusesLayout (l), "3rd order (16 channel) output accepted");
            l.outputBuses.getReference (0) = juce::AudioChannelSet::ambisonic (7);
            CHECK (p.checkBusesLayoutSupported (l), "7th order (64 channel) output accepted");
        }
       #endif
        p.prepareToPlay (48000, 480);
        bool ready = true;
        for (int c = 0; c < bank::kCells; ++c) ready &= p.cellReady (c);
        CHECK (ready, "processor built the bank");
        p.applyPreset (0, false);
        CHECK ((int) p.getModel().mix.size() >= 3, "preset fills the play area");
        auto out = runProcessor (p, 4.0);
        float pk; double rms;
        CHECK (finiteBuf (out, pk, rms) && rms > (OP_SPATIAL ? 0.002 : 0.01) && pk <= 1.0f, "processor output is audible and bounded");
       #if OP_SPATIAL
        CHECK (out.getNumChannels() == 16 && p.ambisonicOrder() == 3, "processor writes 16 channels at 3rd order");
        {
            // the live input, placed in the space
            Model keep = p.getModel();
            p.edit ([] (Model& m) { m.mix.clear(); });
            p.addItem (kLiveCell, 0.75f, space::kHorizonY);
            auto lv = runProcessor (p, 1.0, 48000.0, [] (int, int i) { return 0.3f * std::sin (i * 0.03f); });
            const double lw = chRms (lv, 0), ly = chRms (lv, 1);
            std::printf ("  live input: W %.4f Y %.4f\n", lw, ly);
            CHECK (lw > 0.01 && ly > 0.5 * lw, "live input is encoded (to the right: Y has energy)");
            p.setModel (keep);
        }
       #endif
        p.operatorLength();
        p.operatorPosition();
        const int snap = p.takeSnapshot();
        CHECK (snap > 0, "snapshot taken");
        p.edit ([&] (Model& m) { Segment s; s.id = m.nextId++; s.start = 0; s.len = 0.2f; s.snap = m.snaps.back(); m.segs.push_back (s); });
        p.toggleTimeline();
        CHECK (p.timelinePlaying(), "timeline plays");
        out = runProcessor (p, 3.0);
        CHECK (finiteBuf (out, pk, rms) && rms > 0.005, "timeline output is audible");
        CHECK (p.timelineSeconds() > 2.5 && p.timelineSeconds() < 3.5, "timeline clock advances");
        if (renderDir != juce::File()) writeWav (renderDir.getChildFile ("timeline.wav"), out, 48000);
        p.toggleTimeline();

        juce::MemoryBlock state;
        p.getStateInformation (state);
        OpProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        waitIdle (q);
        CHECK (q.getModel().mix.size() == p.getModel().mix.size() && q.getModel().segs.size() == 1, "processor state restores");

        if (renderDir != juce::File())
        {
            p.renderToFile (renderDir.getChildFile ("render.wav"));
            waitIdle (p);
            CHECK (renderDir.getChildFile ("render.wav").getSize() > 100000, "render to file writes a WAV");
            juce::WavAudioFormat wf;
            if (auto rd = std::unique_ptr<juce::AudioFormatReader> (wf.createReaderFor (new juce::FileInputStream (renderDir.getChildFile ("render.wav")), true)))
                CHECK ((int) rd->numChannels == (OP_SPATIAL ? 16 : 2), "render has the right channel count");
        }

        if (shotDir != juce::File())
        {
            auto shot = [&] (juce::Component& c, const juce::String& name) {
                juce::PNGImageFormat png;
                auto img = c.createComponentSnapshot (c.getLocalBounds(), false, 2.0f);
                juce::FileOutputStream os (shotDir.getChildFile (name + ".png"));
                os.setPosition (0); os.truncate();
                png.writeImageToStream (img, os);
            };
            p.edit ([] (Model& m) { m.mix.clear(); });
            p.applyPreset (2, false);
            p.applyPreset (5, true);
            p.takeSnapshot();
            p.applyPreset (4, false);
            p.takeSnapshot();
            p.edit ([] (Model& m) {
                m.mix.front().effect = fx::Freeze; m.mix.front().fzMode = 1;
                if (m.mix.size() > 2) m.mix[2].effect = fx::Mute;
                Segment s; s.id = m.nextId++; s.start = 0.35f; s.len = 0.25f; s.snap = m.snaps.back(); m.segs.push_back (s);
                m.minutes = 2.5f;
               #if OP_SPATIAL
                if (m.mix.size() > 1) { m.mix[1].motion = motion::Lorenz; m.mix[1].mrate = 1.5f; }
                if (m.mix.size() > 3) m.mix[3].motion = motion::Boids;
                if (m.mix.size() > 2) m.mix[2].motion = motion::Boids;
               #endif
            });
           #if OP_SPATIAL
            p.addItem (kLiveCell, 0.62f, 0.8f);
           #endif
            runProcessor (p, 0.7);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            auto* oe = dynamic_cast<OpEditor*> (ed.get());
            for (int i = 0; i < 12; ++i) oe->tick();
            oe->selectItem (p.getModel().mix.front().id);
            oe->tick();
            shot (*ed, "main");
            oe->setHelpPage (0); oe->tick();
            shot (*ed, "guide");
            oe->setHelpPage (1); oe->tick();
            shot (*ed, "help1");
           #if OP_SPATIAL
            oe->setHelpPage (-1);
            oe->setGlobeView (0.6f, -0.9f);
            for (int i = 0; i < 4; ++i) { runProcessor (p, 0.1); oe->tick(); }
            shot (*ed, "globe");
            oe->setGlobeView (0.0f, 0.0f);
           #endif
            oe->setHelpPage (2); oe->tick();
            shot (*ed, "help");
            oe->setHelpPage (-1);
            ed->setSize (700, 504);
            oe->tick();
            shot (*ed, "small");
            ed->setSize (OpEditor::W, OpEditor::H);
            // a 30 minute piece, zoomed in on its middle
            p.edit ([] (Model& m) {
                m.minutes = 30.0f;
                m.segs.clear();
                for (int k = 0; k < 40; ++k)
                {
                    Segment s; s.id = m.nextId++; s.start = k / 40.0f + 0.004f; s.len = 0.012f + 0.01f * (k % 3);
                    s.snap = m.snaps[(size_t) (k % (int) m.snaps.size())]; s.snap.colour = k % 6;
                    if (k % 4 == 1) { s.start = (k - 1) / 40.0f + 0.004f + 0.012f + 0.01f * ((k - 1) % 3); s.morph = 0.6f; }
                    m.segs.push_back (s);
                }
            });
            oe->setTimelineView (0.0f, 1.0f); oe->tick();
            shot (*ed, "timeline30");
            oe->setTimelineView (0.30f, 0.06f); oe->tick();
            shot (*ed, "timeline30zoom");
        }
    }

    // 6. in a host: parameters, transport, sessions
    {
        struct Head : juce::AudioPlayHead
        {
            bool playing = false; double seconds = 0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i;
                i.setIsPlaying (playing);
                i.setTimeInSeconds (seconds);
                return i;
            }
        };
        auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (400); };   // the 30 Hz timer, also on a slow build machine
        auto raw = [] (OpProcessor& p, const juce::String& id) { return p.params.getRawParameterValue (id)->load(); };
        auto hostSets = [] (OpProcessor& p, const juce::String& id, float plain) {
            auto* prm = p.params.getParameter (id);
            const float v = prm->convertTo0to1 (plain);     // as a plug-in wrapper does for its host
            prm->setValue (v);
            prm->sendValueChangedMessageToListeners (v);
        };
        const auto X = OpProcessor::slotParamId (0, OpProcessor::fX), Y = OpProcessor::slotParamId (0, OpProcessor::fY);
        const auto S = OpProcessor::slotParamId (0, OpProcessor::fStart), L = OpProcessor::slotParamId (0, OpProcessor::fLength);

        OpProcessor p;
        waitIdle (p);
        p.prepareToPlay (48000, 480);
        CHECK (p.getModel().mix.empty() && p.getModel().snaps.empty() && p.getModel().segs.empty(), "a new instance starts empty (nothing random, no preset)");
        bool defaults = true;
        for (auto* prm : p.getParameters()) defaults &= std::abs (prm->getValue() - prm->getDefaultValue()) < 1e-6f;
        CHECK (defaults, "every parameter starts at its default");
        float pk; double rms;
        auto out = runProcessor (p, 0.5);
        CHECK (finiteBuf (out, pk, rms) && pk == 0.0f, "an empty play area is silent");

        // a sound gets the first slot, and the parameters show where it is
        const int id = p.addItem (9, 0.25f, 0.9f);
        CHECK (id > 0 && p.getModel().mix[0].slot == 0, "the first sound takes slot 1");
        CHECK (std::abs (raw (p, X) - 0.25f) < 1e-6f && std::abs (raw (p, Y) - 0.9f) < 1e-6f, "its parameters show its place");
        out = runProcessor (p, 1.0);
        const double loudL = chRms (out, 0), loudR = chRms (out, 1);
        CHECK (loudL > 0.001, "the sound is audible");
        // the host moves it: quieter, and to the other side
        hostSets (p, Y, 0.3f);
        hostSets (p, X, 0.75f);
        out = runProcessor (p, 1.0);
        auto m1 = p.getModel();
        CHECK (std::abs (m1.mix[0].y - 0.3f) < 1e-6f && std::abs (m1.mix[0].x - 0.75f) < 1e-6f, "automation moves the sound");
       #if ! OP_SPATIAL
        {
            juce::AudioBuffer<float> tail (2, 24000);
            for (int ch = 0; ch < 2; ++ch) tail.copyFrom (ch, 0, out, ch, 24000, 24000);
            const double qL = chRms (tail, 0), qR = chRms (tail, 1);
            std::printf ("  level 0.9 at 0.25: L %.4f R %.4f; level 0.3 at 0.75: L %.4f R %.4f\n", loudL, loudR, qL, qR);
            CHECK (qR < 0.25 * loudL && qL < qR && loudR < loudL, "and what is heard follows: quieter, on the other side");
        }
       #else
        juce::ignoreUnused (loudR);
       #endif
        hostSets (p, S, 0.5f);
        hostSets (p, L, 0.1f);
        runProcessor (p, 0.1);
        m1 = p.getModel();
        CHECK (std::abs (m1.mix[0].s - 0.5f) < 1e-6f && std::abs (m1.mix[0].e - 0.6f) < 1e-5f, "loop start / length parameters set the looped part");
        // the play area moves the parameters
        p.edit ([] (Model& m) { m.mix[0].x = 0.1f; m.mix[0].y = 0.8f; m.mix[0].s = 0.2f; m.mix[0].e = 0.7f; });
        runProcessor (p, 0.1);
        m1 = p.getModel();
        CHECK (std::abs (raw (p, X) - 0.1f) < 1e-6f && std::abs (raw (p, L) - 0.5f) < 1e-5f && std::abs (m1.mix[0].x - 0.1f) < 1e-6f
               && std::abs (m1.mix[0].e - 0.7f) < 1e-5f, "moving a sound moves its parameters (and it stays where it was put)");
        // a second sound takes the next slot; removing the first leaves the second in its slot
        const int id2 = p.addItem (20, 0.6f, 0.5f);
        CHECK (p.getModel().mix[1].slot == 1, "the next sound takes slot 2");
        p.edit ([&] (Model& m) { m.mix.erase (m.mix.begin()); });
        CHECK (p.getModel().mix[0].id == id2 && p.getModel().mix[0].slot == 1, "a sound keeps its slot when another leaves");
        const int id3 = p.addItem (30, 0.4f, 0.4f);
        juce::ignoreUnused (id3);
        CHECK (p.getModel().mix[1].slot == 0, "a new sound takes the free slot");

        // snapshots by parameter, on the audio thread
        p.takeSnapshot();                                  // 1: two sounds
        p.edit ([] (Model& m) { m.mix.resize (1); m.mix[0].x = 0.9f; });
        p.takeSnapshot();                                  // 2: one sound
        runProcessor (p, 0.1);
        hostSets (p, "scene", 1.0f);
        runProcessor (p, 0.1);
        CHECK (p.getModel().mix.size() == 2, "Recall Snapshot 1 brings its two sounds back");
        hostSets (p, "scene", 2.0f);
        runProcessor (p, 0.1);
        pump();
        m1 = p.getModel();
        CHECK (m1.mix.size() == 1 && std::abs (m1.mix[0].x - 0.9f) < 1e-6f, "Recall Snapshot 2 brings its one sound back");
        CHECK (std::abs (raw (p, OpProcessor::slotParamId (m1.mix[0].slot, OpProcessor::fX)) - 0.9f) < 1e-6f, "and the parameters follow the recalled snapshot");
        runProcessor (p, 0.1);
        CHECK (p.getModel().mix.size() == 1 && std::abs (p.getModel().mix[0].x - 0.9f) < 1e-6f, "which stays as recalled");
        p.loadSnapshot (p.getModel().snaps[0].id);
        runProcessor (p, 0.1);
        CHECK (p.getModel().mix.size() == 2 && juce::roundToInt (raw (p, "scene")) == 1, "a reel dragged into the play area shows in Recall Snapshot");

        // the timeline: by parameter, and with the host
        p.edit ([] (Model& m) {
            m.minutes = 1.0f;
            Segment a; a.id = m.nextId++; a.start = 0.0f; a.len = 0.25f; a.snap = m.snaps[0]; m.segs.push_back (a);      // 0 - 15 s: two sounds
            Segment b; b.id = m.nextId++; b.start = 0.5f; b.len = 0.25f; b.snap = m.snaps[1]; m.segs.push_back (b);      // 30 - 45 s: one sound
        });
        hostSets (p, "play", 1.0f);
        runProcessor (p, 0.5);
        CHECK (p.timelinePlaying() && ! p.hostRunning(), "Timeline Play starts the timeline");
        hostSets (p, "play", 0.0f);
        runProcessor (p, 0.1);
        CHECK (! p.timelinePlaying(), "and stops it");

        Head head;
        p.setPlayHead (&head);
        head.playing = true; head.seconds = 32.0;
        runProcessor (p, 0.2);
        // (the test tool is not a desktop app, so it has a host transport)
        CHECK (p.timelinePlaying() && p.hostRunning(), "Follow Host: the host's transport plays the timeline");
        CHECK (std::abs (p.timelineSeconds() - 32.0) < 0.05, "at the host's position");
        head.seconds = 70.0;
        runProcessor (p, 0.1);
        CHECK (std::abs (p.timelineSeconds() - 10.0) < 0.05, "past its end the piece comes round again");
        head.seconds = 20.0;
        runProcessor (p, 0.5);            // (what was sounding fades out)
        out = runProcessor (p, 0.5);
        CHECK (finiteBuf (out, pk, rms) && pk < 1.0e-3f, "between two segments the timeline is silent");
        head.playing = false;
        out = runProcessor (p, 0.5);
        CHECK (! p.timelinePlaying() && finiteBuf (out, pk, rms) && rms > 1.0e-4, "the host stops: the play area sounds again");
        hostSets (p, "sync", 0.0f);
        head.playing = true;
        runProcessor (p, 0.2);
        CHECK (! p.timelinePlaying(), "with Follow Host off the host's transport does nothing");
        hostSets (p, "sync", 1.0f);
        head.playing = false;
        runProcessor (p, 0.1);

        // the session: everything comes back, nothing is recalled or started by itself
        hostSets (p, "play", 1.0f);
        runProcessor (p, 0.1);
        pump();
        p.setEditorWidth (800);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        hostSets (p, "play", 0.0f);
        runProcessor (p, 0.1);
        const auto pm = p.getModel();
        OpProcessor q;
        waitIdle (q);
        q.prepareToPlay (48000, 480);
        q.setStateInformation (state.getData(), (int) state.getSize());
        waitIdle (q);
        runProcessor (q, 0.2);
        pump();
        const auto qm = q.getModel();
        bool same = qm.mix.size() == pm.mix.size() && qm.snaps.size() == pm.snaps.size() && qm.segs.size() == pm.segs.size();
        for (size_t k = 0; same && k < qm.mix.size(); ++k)
            same = qm.mix[k].cell == pm.mix[k].cell && qm.mix[k].slot == pm.mix[k].slot && std::abs (qm.mix[k].x - pm.mix[k].x) < 1e-6f
                   && std::abs (qm.mix[k].y - pm.mix[k].y) < 1e-6f && std::abs (qm.mix[k].s - pm.mix[k].s) < 1e-6f && std::abs (qm.mix[k].e - pm.mix[k].e) < 1e-5f;
        CHECK (same, "a session brings the play area, reels and timeline back");
        bool paramsSame = true;
        for (int k = 0; k < p.getParameters().size(); ++k)
            if (std::abs (p.getParameters()[k]->getValue() - q.getParameters()[k]->getValue()) > 1e-6f)
            {
                paramsSame = false;
                std::printf ("  parameter %s: %f / %f\n", p.getParameters()[k]->getName (40).toRawUTF8(), p.getParameters()[k]->getValue(), q.getParameters()[k]->getValue());
            }
        CHECK (paramsSame, "and every parameter");
        CHECK (! q.timelinePlaying() && raw (q, "play") < 0.5f, "the timeline does not start by itself in a reopened session");
        CHECK (q.editorWidth() == 800, "the editor's size comes back");
        {
            std::unique_ptr<juce::AudioProcessorEditor> eq (q.createEditor()), ep (OpProcessor().createEditor());
            CHECK (eq->getWidth() == 800 && eq->getHeight() == 576, "the editor opens at the size it had in the session");
            CHECK (ep->getWidth() == OpEditor::W && ep->getHeight() == OpEditor::H, "a new editor opens at its normal size");
            eq->setSize (700, 504);
            CHECK (q.editorWidth() == 700, "resizing the editor is remembered");
        }
        const auto outP = runProcessor (p, 1.0), outQ = runProcessor (q, 1.0);
        juce::ignoreUnused (outP, outQ);

        // a session saved by 1.3 (no "Sound nn" parameters): they take the play area's values
        {
            auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto root = juce::ValueTree::fromXml (*xml);
            auto prm = root.getChildWithName ("params");
            for (int k = prm.getNumChildren(); --k >= 0;)
            {
                const auto pid = prm.getChild (k)["id"].toString();
                if (pid.length() == 4 && pid.startsWithChar ('s') && pid != "sync") prm.removeChild (k, nullptr);
                else if (pid == "play" || pid == "sync" || pid == "scene") prm.removeChild (k, nullptr);
            }
            for (auto item : root.getChildWithName ("model").getChildWithName ("mix")) item.removeProperty ("slot", nullptr);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*root.createXml(), old);
            OpProcessor o;
            waitIdle (o);
            o.prepareToPlay (48000, 480);
            o.setStateInformation (old.getData(), (int) old.getSize());
            waitIdle (o);
            runProcessor (o, 0.2);
            pump();
            const auto om = o.getModel();
            bool ok = om.mix.size() == pm.mix.size();
            for (size_t k = 0; ok && k < om.mix.size(); ++k)
                ok = om.mix[k].slot == (int) k && std::abs (om.mix[k].x - pm.mix[k].x) < 1e-6f && std::abs (om.mix[k].y - pm.mix[k].y) < 1e-6f
                     && std::abs (raw (o, OpProcessor::slotParamId ((int) k, OpProcessor::fX)) - pm.mix[k].x) < 1e-6f
                     && std::abs (raw (o, OpProcessor::slotParamId ((int) k, OpProcessor::fY)) - pm.mix[k].y) < 1e-6f;
            CHECK (ok, "a 1.3 session opens as it was, and its sounds get parameters");
        }
    }

    std::printf (failures == 0 ? "\nall checks passed\n" : "\n%d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
