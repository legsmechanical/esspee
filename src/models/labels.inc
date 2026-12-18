// Option labels, indexed by raw value: the value lists of the SP-404MKII MFX
// List. Keep option text short: the knob grid shows about four characters.

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kDiv16[] = {"1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1"};
constexpr const char *kSync16[] = {"OFF", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1"};
constexpr const char *kSync22[] = {"OFF", "2/1", "1/1D", "2/1T", "1/1", "1/2D", "1/1T", "1/2", "1/4D", "1/2T", "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/32D", "1/16T", "1/32", "1/32T", "1/64", "1/64T"};
constexpr const char *kSync9[] = {"OFF", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"};
constexpr const char *kHighDamp[] = {"630", "800", "1k", "1.25k", "1.6k", "2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k", "10k", "12.5k", "FLAT"};
constexpr const char *kLowDamp[] = {"FLAT", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630", "800"};
constexpr const char *kLowCut[] = {"FLAT", "20", "25", "31", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630", "800"};
constexpr const char *kHfDamp[] = {"200", "250", "315", "400", "500", "630", "800", "1k", "1.25k", "1.6k", "2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k", "OFF"};
constexpr const char *kMidHz[] = {"200", "250", "315", "400", "500", "630", "800", "1k", "1.25k", "1.6k", "2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k"};
constexpr const char *kEqLow[] = {"20", "25", "31", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400"};
constexpr const char *kEqHigh[] = {"2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k", "10k", "12.5k", "16k"};
constexpr const char *kHpfLpf[] = {"HPF", "LPF"};
constexpr const char *kLpfBpfHpf[] = {"LPF", "BPF", "HPF"};
constexpr const char *kLpfBpf[] = {"LPF", "BPF"};
constexpr const char *kReverbType[] = {"AMBI", "ROOM", "HAL1", "HAL2"};
constexpr const char *kJuno[] = {"J1", "J2", "J12", "JX1", "JX2"};
constexpr const char *kTapeMode[] = {"S", "M", "L", "S+M", "S+L", "M+L", "SML"};
constexpr const char *kTremType[] = {"TRE", "PAN"};
constexpr const char *kWave[] = {"TRI", "SQR", "SIN", "SAW1", "SAW2", "TRP"};
constexpr const char *kStopRate[] = {"4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64"};
constexpr const char *kDownRate[] = {"2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32"};
constexpr const char *kSlicerMode[] = {"LEG", "SLSH"};
constexpr const char *kScatterDepth[] = {"10", "20", "30", "40", "50", "60", "70", "80", "90", "100"};
constexpr const char *kScatterSpeed[] = {"SNGL", "DBL"};
constexpr const char *kZanMode[] = {"2TAP", "3TAP", "4TAP"};
constexpr const char *kKdmMode[] = {"SNGL", "PAN"};
constexpr const char *kSpread[] = {"UNI", "TINY", "SML", "MED", "HUGE"};
constexpr const char *kScale[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B", "Cm", "C#m", "Dm", "Ebm", "Em", "Fm", "F#m", "Gm", "Abm", "Am", "Bbm", "Bm"};
constexpr const char *kNoteStep[] = {"-17", "-16", "-15", "-14", "-13", "-12", "-11", "-10", "-9", "-8", "-7", "-6", "-5", "-4", "-3", "-2", "-1", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18"};
constexpr const char *kChord[] = {"Root", "Oct", "UpDn", "P5", "m3", "m5", "m7", "m7o", "m9", "m11", "M3", "M5", "M7", "M7o", "M9", "M11"};
constexpr const char *kBackLen[] = {"1/1", "1/2", "1/4", "1/8", "1/16"};
constexpr const char *kAmp[] = {"JC", "TWIN", "BG", "MTCH", "MS", "SLDN"};
constexpr const char *kHarmony[] = {"Root", "P5", "Oct", "UpDn", "UDP5", "3rd", "5Up", "5Dn", "7Up", "7Dn"};
constexpr const char *kKey[] = {"CHRO", "A", "Bb", "B", "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab"};
constexpr const char *kCompMode[] = {"COMP", "LIMIT"};
constexpr const char *kSbfType[] = {"SBF1", "SBF2", "SBF3", "SBF4", "SBF5", "SBF6"};
constexpr const char *kCloudPitch[] = {"-12.0", "-11.8", "-11.6", "-11.4", "-11.2", "-11.0", "-10.8", "-10.6", "-10.4", "-10.2", "-10.0", "-9.8", "-9.6", "-9.4", "-9.2", "-9.0", "-8.8", "-8.6", "-8.4", "-8.2", "-8.0", "-7.8", "-7.6", "-7.4", "-7.2", "-7.0", "-6.8", "-6.6", "-6.4", "-6.2", "-6.0", "-5.8", "-5.6", "-5.4", "-5.2", "-5.0", "-4.8", "-4.6", "-4.4", "-4.2", "-4.0", "-3.8", "-3.6", "-3.4", "-3.2", "-3.0", "-2.8", "-2.6", "-2.4", "-2.2", "-2.0", "-1.8", "-1.6", "-1.4", "-1.2", "-1.0", "-0.8", "-0.6", "-0.4", "-0.2", "0.0", "+0.2", "+0.4", "+0.6", "+0.8", "+1.0", "+1.2", "+1.4", "+1.6", "+1.8", "+2.0", "+2.2", "+2.4", "+2.6", "+2.8", "+3.0", "+3.2", "+3.4", "+3.6", "+3.8", "+4.0", "+4.2", "+4.4", "+4.6", "+4.8", "+5.0", "+5.2", "+5.4", "+5.6", "+5.8", "+6.0", "+6.2", "+6.4", "+6.6", "+6.8", "+7.0", "+7.2", "+7.4", "+7.6", "+7.8", "+8.0", "+8.2", "+8.4", "+8.6", "+8.8", "+9.0", "+9.2", "+9.4", "+9.6", "+9.8", "+10.0", "+10.2", "+10.4", "+10.6", "+10.8", "+11.0", "+11.2", "+11.4", "+11.6", "+11.8", "+12.0"};
constexpr const char *kNoteName[] = {"C-1", "C#-1", "D-1", "Eb-1", "E-1", "F-1", "F#-1", "G-1", "Ab-1", "A-1", "Bb-1", "B-1", "C0", "C#0", "D0", "Eb0", "E0", "F0", "F#0", "G0", "Ab0", "A0", "Bb0", "B0", "C1", "C#1", "D1", "Eb1", "E1", "F1", "F#1", "G1", "Ab1", "A1", "Bb1", "B1", "C2", "C#2", "D2", "Eb2", "E2", "F2", "F#2", "G2", "Ab2", "A2", "Bb2", "B2", "C3", "C#3", "D3", "Eb3", "E3", "F3", "F#3", "G3", "Ab3", "A3", "Bb3", "B3", "C4", "C#4", "D4", "Eb4", "E4", "F4", "F#4", "G4", "Ab4", "A4", "Bb4", "B4", "C5", "C#5", "D5", "Eb5", "E5", "F5", "F#5", "G5", "Ab5", "A5", "Bb5", "B5", "C6", "C#6", "D6", "Eb6", "E6", "F6", "F#6", "G6", "Ab6", "A6", "Bb6", "B6", "C7", "C#7", "D7", "Eb7", "E7", "F7", "F#7", "G7", "Ab7", "A7", "Bb7", "B7", "C8", "C#8", "D8", "Eb8", "E8", "F8", "F#8", "G8", "Ab8", "A8", "Bb8", "B8", "C9", "C#9", "D9", "Eb9", "E9", "F9", "F#9", "G9"};
// Isolator level in dB at every fifth raw value, as the unit shows it.
constexpr const char *kIsoLevel[] = {"-INF", "-33.8", "-27.6", "-23.9", "-21.2", "-19.0", "-17.2", "-15.7", "-14.3", "-13.1", "-12.0", "-10.9", "-9.9", "-9.0", "-8.2", "-7.4", "-6.6", "-5.8", "-5.1", "-4.4", "-3.8", "-3.1", "-2.5", "-1.9", "-1.3", "-0.7", "0.0", "+0.5", "+1.0", "+1.6", "+2.1", "+2.6", "+3.1", "+3.6", "+4.1", "+4.6", "+5.1", "+5.6", "+6.1", "+6.6", "+7.0", "+7.5", "+8.0", "+8.4", "+8.9", "+9.3", "+9.8", "+10.2", "+10.7", "+11.1", "+11.6", "+12.0"};
