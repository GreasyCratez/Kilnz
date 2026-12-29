// Kilnz - a stereo heat box: eight drive circuits, a multimode filter and equaliser, seven digital blocks,
// an envelope and two LFOs. GreasyCratez. SPDX-License-Identifier: MIT
//
//   in -> [blocks in the Flow order: bits, HEAT, warble, compressor, bass focus, chorus, delay, reverb] -> volume -> out
//   HEAT = drive > circuit > dirt (2x / 4x) > filter > EQ > level > mix with the dry input > gate
//
// The engine is kz_engine.h / kz_heat.h / kz_fx.h; this file is the parameter list, programs and value texts.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "kz_engine.h"
#include "kz_programs.h"

#include <cstdio>

class Kilnz : public mpc::Plugin {
  public:
    Kilnz() : mpc::Plugin(makeInfo()) {
        using namespace mpc;
        using namespace kz;
        // Order is the order of kz::P. Never reorder; append only.
        auto u7 = [this](const char* id, const char* name, int def) { addParam(intParam(id, name, 0, 127, def)); };
        auto bi = [this](const char* id, const char* name, int def) { addParam(intParam(id, name, -64, 63, def)); };
        auto sw = [this](const char* id, const char* name, bool def) { addParam(boolParam(id, name, def)); };
        auto ch = [this](const char* id, const char* name, std::vector<std::string> c, int def) { addParam(choiceParam(id, name, std::move(c), def)); };
        std::vector<std::string> circuits(kCircuitName, kCircuitName + kCircuits), flows(kFlowName, kFlowName + kFlows), dests;
        for (const Dest& d : kDest) dests.push_back(d.name);
        std::vector<std::string> times, mults;
        for (float t : kTime128) { char b[16]; std::snprintf(b, sizeof b, "%g", double(int(t * 100 + 0.5f) / 100.0)); times.push_back(std::string(b) + "/128"); }
        for (int bank = 0; bank < 2; ++bank)
            for (int i = 0; i < 12; ++i) { char b[16]; std::snprintf(b, sizeof b, "%s x%d", bank ? "120" : "BPM", 1 << i); mults.push_back(b); }

        addParam(floatParam("volume", "Volume", -36.0f, 12.0f, 0.0f, "dB", 1));
        u7("drive", "Drive", 48);
        ch("circuit", "Circuit", circuits, 1);
        u7("level", "Level", 100);
        u7("mix", "Mix", 127);
        u7("freq", "Frequency", 127);
        u7("reso", "Resonance", 0);
        ch("type", "Filter Type", {"LP2", "LP1", "BP", "HP1", "HP2", "Notch", "Peak"}, 0);
        sw("filteron", "Filter On", true);
        bi("eqlo", "EQ Low", 0);
        bi("eqhi", "EQ High", 0);
        sw("active", "Active", true);
        bi("envamt", "Env Amt", 0);
        bi("lfoamt", "LFO Amt", 0);
        bi("freqpan", "Freq Pan", 0);
        u7("dirt", "Dirt", 0);
        u7("gatethr", "Gate Thresh", 0);
        u7("gatehold", "Gate Hold", 10);
        u7("gaterel", "Gate Release", 40);
        u7("gaterange", "Gate Range", 127);
        ch("flow", "Flow", flows, 0);
        sw("fxon", "FX Blocks", true);
        ch("quality", "Quality", {"2x", "4x"}, 0);

        sw("bitson", "Bits On", false);
        u7("bitsrate", "Bits SRR", 0);
        addParam(intParam("bitsdepth", "Bits Depth", 2, 16, 16));
        bi("bitsfilter", "Bits Filter", 0);
        u7("bitsmix", "Bits Mix", 127);

        sw("warbon", "Warble On", false);
        u7("warbdepth", "Warble Depth", 40);
        u7("warbspeed", "Warble Speed", 0);
        u7("warbbase", "Warble Base", 0);
        u7("warbwidth", "Warble Width", 127);
        u7("warbnoise", "Noise Level", 0);
        u7("warbhpf", "Noise HPF", 40);
        u7("warbstereo", "Warble Stereo", 40);
        u7("warbmix", "Warble Mix", 127);

        sw("compon", "Comp On", false);
        addParam(intParam("compthr", "Comp Thresh", -60, 0, -24, "dB"));
        u7("compatk", "Comp Attack", 60);
        u7("comprel", "Comp Release", 60);
        addParam(intParam("compgain", "Comp Makeup", -12, 24, 4, "dB"));
        ch("compratio", "Comp Ratio", {"1.5:1", "2:1", "3:1", "4:1", "6:1", "8:1", "16:1", "20:1"}, 3);
        bi("compsc", "Comp SC Filter", 0);
        u7("compmix", "Comp Mix", 127);

        ch("bassmode", "Bass Focus", {"Off", "Stereo", "Mono"}, 0);
        u7("bassxover", "Bass Xover", 45);
        u7("basslo", "Bass Lows", 127);
        u7("basshi", "Bass Highs", 127);

        sw("choon", "Chorus On", false);
        u7("chodepth", "Chorus Depth", 60);
        u7("chospeed", "Chorus Speed", 50);
        u7("chowidth", "Chorus Width", 127);
        u7("chomix", "Chorus Mix", 80);

        sw("delon", "Delay On", false);
        ch("deltime", "Delay Time", times, 11);
        sw("delping", "Ping Pong", false);
        bi("delwidth", "Delay Width", 0);
        u7("delfeed", "Delay Feed", 50);
        u7("delhpf", "Delay HPF", 20);
        u7("dellpf", "Delay LPF", 100);
        u7("delmix", "Delay Mix", 40);

        sw("revon", "Reverb On", false);
        u7("revpre", "Rev Predelay", 10);
        u7("revdecay", "Rev Decay", 60);
        u7("revfreq", "Rev Damp Freq", 70);
        u7("revgain", "Rev Damp Gain", 70);
        u7("revhpf", "Rev HPF", 20);
        u7("revlpf", "Rev LPF", 110);
        u7("revmix", "Rev Mix", 35);

        ch("envmode", "Env Mode", {"AR", "AD", "Follow"}, 2);
        u7("envatk", "Env Attack", 30);
        u7("envrel", "Env Release", 60);
        u7("envtrig", "Env Trig Lvl", 16);
        u7("envbase", "Env Base", 0);
        u7("envwidth", "Env Width", 127);
        ch("envdest1", "Env Dest 1", dests, 0);
        bi("envdep1", "Env Depth 1", 0);
        ch("envdest2", "Env Dest 2", dests, 0);
        bi("envdep2", "Env Depth 2", 0);

        for (int i = 0; i < 2; ++i) {
            static const char* ids[2][10] = {{"l1speed", "l1mult", "l1wave", "l1start", "l1fade", "l1mode", "l1dest1", "l1dep1", "l1dest2", "l1dep2"},
                                             {"l2speed", "l2mult", "l2wave", "l2start", "l2fade", "l2mode", "l2dest1", "l2dep1", "l2dest2", "l2dep2"}};
            static const char* names[2][10] = {{"LFO1 Speed", "LFO1 Mult", "LFO1 Wave", "LFO1 Start", "LFO1 Fade", "LFO1 Mode", "LFO1 Dest 1", "LFO1 Depth 1", "LFO1 Dest 2", "LFO1 Depth 2"},
                                               {"LFO2 Speed", "LFO2 Mult", "LFO2 Wave", "LFO2 Start", "LFO2 Fade", "LFO2 Mode", "LFO2 Dest 1", "LFO2 Depth 1", "LFO2 Dest 2", "LFO2 Depth 2"}};
            bi(ids[i][0], names[i][0], 16);
            ch(ids[i][1], names[i][1], mults, i ? 2 : 3);
            ch(ids[i][2], names[i][2], {"Triangle", "Sine", "Square", "Saw", "Exp", "Ramp", "Random"}, i ? 0 : 1);
            u7(ids[i][3], names[i][3], 0);
            bi(ids[i][4], names[i][4], 0);
            ch(ids[i][5], names[i][5], {"Free", "Trig", "Hold", "One", "Half"}, 0);
            ch(ids[i][6], names[i][6], dests, 0);
            bi(ids[i][7], names[i][7], 0);
            ch(ids[i][8], names[i][8], dests, 0);
            bi(ids[i][9], names[i][9], 0);
        }

        auto amt = [this](const char* id, const char* name) { addParam(floatParam(id, name, 0.0f, 1.0f, 0.0f, "", 2)); };
        amt("bstarve", "Starve");
        amt("bleak", "Leak");
        amt("bhum", "Hum");
        amt("bjoint", "Cold Joint");
        amt("bsample", "Lost Clock");
        amt("bheat", "Overheat");
        ch("bdiode", "Diodes", {"Stock", "Germanium", "LEDs"}, 0);
        sw("bend", "Bend", false);

        std::vector<float> defaults;
        for (int i = 0; i < numParams(); ++i) defaults.push_back(get(i));
        for (const kz::Program& p : kz::kPrograms) addProgram(p.name, kz::programValues(p, defaults));
        engine_.alloc();
    }

    void prepare(double sampleRate, int) override { rate_ = float(sampleRate > 1000 ? sampleRate : 44100); flagPrepare_.store(true); }
    void reset() override { flagReset_.store(true); }

    void process(mpc::ProcessContext& ctx) override {
        if (flagPrepare_.exchange(false)) { engine_.prepare(rate_); flagReset_.store(false); }
        if (flagReset_.exchange(false)) engine_.reset();
        float P[kz::kCount];
        for (int i = 0; i < kz::kCount; ++i) P[i] = get(i);
        const int n = ctx.numFrames;
        float* L = ctx.outputs[0];
        float* R = ctx.outputs[1];
        for (int i = 0; i < n; ++i) {                    // NaN and runaway input are shut out here
            const float l = ctx.inputs[0][i], r = ctx.inputs[1][i];
            L[i] = l >= -8.0f && l <= 8.0f ? l : 0.0f;
            R[i] = r >= -8.0f && r <= 8.0f ? r : 0.0f;
        }
        kz::Transport t;
        if (ctx.transport.valid) {
            if (ctx.transport.tempoValid && ctx.transport.bpm > 20 && ctx.transport.bpm < 999) bpm_ = ctx.transport.bpm;
            t.playing = ctx.transport.playing && ctx.transport.ppqValid;
            t.ppq = ctx.transport.ppqPos;
        }
        t.bpm = bpm_;
        engine_.process(P, L, R, n, t);
    }

    bool formatValue(int index, float v, std::string& out) override {
        using namespace kz;
        char b[32];
        const int i = int(v + (v < 0 ? -0.5f : 0.5f));
        switch (index) {
        case kFreq: {
            const float hz = 20.0f * std::pow(2.0f, v / 127.0f * 9.9658f);
            if (hz >= 1000) std::snprintf(b, sizeof b, "%.1f kHz", double(hz / 1000.0f)); else std::snprintf(b, sizeof b, "%.0f Hz", double(hz));
            break;
        }
        case kGateThr: if (i <= 0) return out = "Off", true; std::snprintf(b, sizeof b, "%.0f dB", double(-72.0f + v / 127.0f * 66.0f)); break;
        case kWarbSpeed: if (i > 0) return false; return out = "Random", true;
        case kBitsDepth: std::snprintf(b, sizeof b, "%d bit", i); break;
        case kBitsFilter: case kCompSc:
            if (i == 0) return out = "Off", true;
            std::snprintf(b, sizeof b, "%s %d", i < 0 ? "LP" : "HP", i < 0 ? -i : i); break;
        case kRevDecay: std::snprintf(b, sizeof b, "%.1f s", double(Reverb::rt60(v))); break;
        case kCompAtk: std::snprintf(b, sizeof b, "%.1f ms", double(Comp::attackSeconds(v) * 1000)); break;
        case kCompRel: std::snprintf(b, sizeof b, "%.0f ms", double(Comp::releaseSeconds(v) * 1000)); break;
        case kEqLo: case kEqHi: case kEnvAmt: case kLfoAmt: case kFreqPan:
            std::snprintf(b, sizeof b, "%+d", i); break;
        default: return false;
        }
        out = b; return true;
    }

  private:
    static mpc::PluginInfo makeInfo() {
        mpc::PluginInfo info;
        info.name = "Kilnz";
        info.vendor = "GreasyCratez";
        info.uniqueId = MPC_FOURCC('K', 'l', 'n', 'z');
        info.version = 1000;
        info.isInstrument = false;
        info.numInputs = 2;
        info.numOutputs = 2;
        info.tailSamples = 44100 * 8;
        return info;
    }

    kz::Engine engine_;
    float rate_ = 44100;
    double bpm_ = 120;
    std::atomic<bool> flagPrepare_{true}, flagReset_{false};
};

GC_PLUGIN_ENTRY(Kilnz)
