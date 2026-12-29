"""What stands where: the Q-Link columns of every page, as (kind, parameter name, printed name). Shared by the bake and
the skin. kind "knob" = a knob with its value under it, "key" = a lit on / off key.
"""
K, S = "knob", "key"


def k(p, n=None):
    return (K, p, n or p.upper())


def s(p, n):
    return (S, p, n)


def lfo(i):
    """The two columns of one LFO."""
    q, n = "LFO%d " % i, " %d" % i
    return [[k(q + "Speed", "SPEED" + n), k(q + "Mult", "MULT" + n), k(q + "Wave", "WAVE" + n), k(q + "Start", "PHASE" + n)],
            [k(q + "Mode", "MODE" + n), k(q + "Fade", "FADE" + n), k(q + "Dest 1", "DEST" + n), k(q + "Depth 1", "DEPTH" + n)]]


# name, function key (0..), sub tab, columns
PAGES = [
    ("HEAT", 0, 0, [[k("Drive"), k("Circuit"), k("Level"), k("Mix")],
                    [k("Frequency"), k("Resonance"), k("Filter Type"), s("Filter On", "FILTER")],
                    [k("EQ Low"), k("EQ High"), k("Gate Thresh", "GATE"), k("Volume")],
                    [k("Env Amt", "ENV > FREQ"), k("LFO Amt", "LFO1 > FREQ"), k("Freq Pan"), k("Dirt")]]),
    ("FLOW", 1, 0, [[k("Flow", "ORDER"), s("FX Blocks", "FX BLOCKS"), k("Quality"), s("Active", "ACTIVE")],
                    [k("Gate Thresh", "GATE"), k("Gate Hold", "HOLD"), k("Gate Release", "RELEASE"), k("Gate Range", "RANGE")],
                    [s("Bits On", "BITS"), s("Warble On", "WARBLE"), s("Comp On", "COMPRESSOR"), k("Bass Focus")],
                    [s("Chorus On", "CHORUS"), s("Delay On", "DELAY"), s("Reverb On", "REVERB")]]),
    ("BITS WARBLE", 2, 0, [[k("Bits SRR", "BITS SRR"), k("Bits Depth"), k("Bits Filter"), k("Bits Mix")],
                           [k("Warble Depth", "DEPTH"), k("Warble Speed", "SPEED"), k("Warble Base", "BASE"), k("Warble Width", "WIDTH")],
                           [k("Noise Level", "NOISE"), k("Noise HPF"), k("Warble Stereo", "STEREO"), k("Warble Mix")],
                           [k("Bass Focus"), k("Bass Xover"), k("Bass Lows"), k("Bass Highs")]]),
    ("COMP CHORUS", 2, 1, [[k("Comp Thresh", "THRESHOLD"), k("Comp Attack", "ATTACK"), k("Comp Release", "RELEASE"), k("Comp Makeup", "MAKEUP")],
                           [k("Comp Ratio", "RATIO"), k("Comp SC Filter", "SIDE FILTER"), k("Comp Mix"), s("Comp On", "COMPRESSOR")],
                           [k("Chorus Depth", "DEPTH"), k("Chorus Speed", "SPEED"), k("Chorus Width", "WIDTH"), k("Chorus Mix")],
                           [s("Chorus On", "CHORUS"), k("Flow", "ORDER"), s("FX Blocks", "FX BLOCKS"), k("Quality")]]),
    ("DELAY REVERB", 2, 2, [[k("Delay Time", "TIME"), s("Ping Pong", "PING PONG"), k("Delay Width", "WIDTH"), k("Delay Feed", "FEEDBACK")],
                            [k("Delay HPF"), k("Delay LPF"), k("Delay Mix"), s("Delay On", "DELAY")],
                            [k("Rev Predelay", "PREDELAY"), k("Rev Decay", "DECAY"), k("Rev Damp Freq", "DAMP FREQ"), k("Rev Damp Gain", "DAMP GAIN")],
                            [k("Rev HPF", "REVERB HPF"), k("Rev LPF", "REVERB LPF"), k("Rev Mix", "REVERB MIX"), s("Reverb On", "REVERB")]]),
    ("ENV", 3, 0, [[k("Env Mode", "MODE"), k("Env Attack", "ATTACK"), k("Env Release", "RELEASE"), k("Env Trig Lvl", "TRIG LEVEL")],
                   [k("Env Base", "LISTEN BASE"), k("Env Width", "LISTEN WIDTH"), k("Env Amt", "ENV > FREQ"), k("LFO Amt", "LFO1 > FREQ")],
                   [k("Env Dest 1", "ENV DEST A"), k("Env Depth 1", "ENV DEPTH A"), k("Env Dest 2", "ENV DEST B"), k("Env Depth 2", "ENV DEPTH B")],
                   [k("LFO1 Dest 2", "LFO1 DEST B"), k("LFO1 Depth 2", "LFO1 DEPTH B"), k("LFO2 Dest 2", "LFO2 DEST B"), k("LFO2 Depth 2", "LFO2 DEPTH B")]]),
    ("LFO", 3, 1, lfo(1) + lfo(2)),
]
# the plates to bake: page name -> plate name
PLATE = {"HEAT": "face", "FLOW": "flow", "BITS WARBLE": "fx1", "COMP CHORUS": "fx2", "DELAY REVERB": "fx3", "ENV": "env", "LFO": "lfo"}
