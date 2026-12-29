#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

namespace dsp = juce::dsp;
constexpr int N = 14;
struct Def { const char* id; const char* name; float lo, hi; };
static const Def defs[N] = {
    {"gate","Gate dB",-80,-20}, {"lowcut","Corte grave Hz",20,500}, {"warm","Calidez dB",-6,6},
    {"pres","Presencia dB",-6,6}, {"air","Aire dB",-6,8}, {"highcut","Corte agudo Hz",2500,20000},
    {"deess","De-Esser %",0,100}, {"thresh","Comp umbral dB",-40,0}, {"ratio","Comp ratio",1,10},
    {"sat","Saturacion %",0,100}, {"dbl","Doblador %",0,100}, {"delay","Delay %",0,100},
    {"verb","Reverb %",0,100}, {"out","Salida dB",-12,12}};

struct Preset { const char* name; float v[N]; };
//  gate low warm pres air high deess thr ratio sat dbl dly verb out
static const Preset presets[] = {
 {"Bachata romantica", {-55, 90,2,1.5f,3,20000,40,-20,3,  20,15,22,28,2}},
 {"Bachata moderna",   {-52,100,1,3,  4,20000,50,-24,4,  25,25,18,18,2}},
 {"Bachata tradicional",{-58,80,2,1,  1,16000,30,-16,2.5f,15,0,10,20,1}},
 {"Voz masculina grave",{-55,75,-1,3, 3,20000,35,-20,3.5f,20,10,15,18,2}},
 {"Voz masculina aguda",{-55,100,2,1, 2,20000,45,-20,3,  20,10,18,20,2}},
 {"Voz femenina",      {-55,130,1,2,  3,20000,50,-20,3,  15,15,18,24,2}},
 {"Voz principal",     {-52,95,1,2.5f,3,20000,45,-22,4,  20,10,14,16,2}},
 {"Coros y segunda",   {-50,150,0,-1, 2,18000,55,-24,4,  10,60,15,35,0}},
 {"Efecto telefono",   {-50,450,-6,6,-6,3200, 0,-24,6,  60,0, 10, 8,0}},
 {"Estudio limpio",    {-60,80,0,1.5f,2,20000,35,-18,2.5f,10,0, 0,10,1}}};

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < N; ++i)
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{defs[i].id, 1}, defs[i].name,
              juce::NormalisableRange<float>(defs[i].lo, defs[i].hi, 0.1f), presets[0].v[i]));
    return l;
}

class Processor : public juce::AudioProcessor
{
public:
    juce::AudioProcessorValueTreeState state;

    Processor() : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
        state(*this, nullptr, "PARAMS", layout()) {}

    bool isBusesLayoutSupported(const BusesLayout& b) const override
    {
        const int in = b.getMainInputChannels(), out = b.getMainOutputChannels();
        return (out == 1 || out == 2) && in >= 1 && in <= out;
    }

    void prepareToPlay(double rate, int block) override
    {
        sr = rate;
        const dsp::ProcessSpec spec{rate, (juce::uint32) block, 2};
        updateFilters();
        for (auto& f : eq) f.prepare(spec);
        gate.prepare(spec); comp.prepare(spec); chorus.prepare(spec);
        reverb.prepare(spec); gain.prepare(spec); limiter.prepare(spec); split.prepare(spec);
        line.prepare(spec);
        line.setMaximumDelayInSamples((int) (rate * 2.0));
        split.setCutoffFrequency(6000.0f);
        gate.setRatio(4.0f); gate.setAttack(2.0f); gate.setRelease(150.0f);
        comp.setAttack(8.0f); comp.setRelease(100.0f);
        chorus.setRate(0.3f); chorus.setDepth(0.15f); chorus.setCentreDelay(22.0f); chorus.setFeedback(0.0f);
        gain.setRampDurationSeconds(0.02);
        limiter.setThreshold(-1.0f); limiter.setRelease(80.0f);
        env = 0.0f;
    }
    void releaseResources() override {}

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples(), ch = juce::jmin(2, buffer.getNumChannels());
        if (getTotalNumInputChannels() == 1 && ch == 2) buffer.copyFrom(1, 0, buffer, 0, 0, n);

        dsp::AudioBlock<float> audio(buffer);
        dsp::ProcessContextReplacing<float> ctx(audio);

        gate.setThreshold(val("gate"));
        gate.process(ctx);
        updateFilters();
        for (auto& f : eq) f.process(ctx);

        // De-esser: reduce solo la banda aguda cuando supera el umbral
        const float amount = val("deess") / 100.0f;
        const float release = std::exp(-1.0f / (float) (0.05 * sr));
        for (int i = 0; i < n; ++i)
        {
            float low[2] {}, high[2] {}, peak = 0.0f;
            for (int c = 0; c < ch; ++c)
            {
                split.processSample(c, buffer.getSample(c, i), low[c], high[c]);
                peak = juce::jmax(peak, std::abs(high[c]));
            }
            env = juce::jmax(peak, env * release);
            const float g = env > 0.05f ? std::pow(0.05f / env, amount * 0.8f) : 1.0f;
            for (int c = 0; c < ch; ++c) buffer.setSample(c, i, low[c] + high[c] * g);
        }

        comp.setThreshold(val("thresh"));
        comp.setRatio(val("ratio"));
        comp.process(ctx);

        const float sat = val("sat") / 100.0f, drive = 1.0f + 3.0f * sat;
        for (int c = 0; c < ch; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int i = 0; i < n; ++i) d[i] += sat * (std::tanh(drive * d[i]) / drive - d[i]);
        }

        chorus.setMix(val("dbl") / 200.0f);
        chorus.process(ctx);

        // Delay de corchea con puntillo, sincronizado al tempo del DAW
        double bpm = 130.0;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
                if (auto t = pos->getBpm()) bpm = juce::jlimit(40.0, 300.0, *t);
        line.setDelay((float) (sr * 45.0 / bpm));
        const float wet = val("delay") / 200.0f;
        for (int c = 0; c < ch; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int i = 0; i < n; ++i)
            {
                const float echo = line.popSample(c);
                line.pushSample(c, d[i] + echo * 0.3f);
                d[i] += echo * wet;
            }
        }

        juce::Reverb::Parameters r;
        r.roomSize = 0.55f; r.damping = 0.5f; r.width = 1.0f;
        r.wetLevel = val("verb") * 0.0025f; r.dryLevel = 0.5f;
        reverb.setParameters(r);
        reverb.process(ctx);

        gain.setGainDecibels(val("out"));
        gain.process(ctx);
        limiter.process(ctx);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Bachata Vocal Pro"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& data) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size)) state.replaceState(juce::ValueTree::fromXml(*xml));
    }

private:
    float val(const char* id) const { return state.getRawParameterValue(id)->load(); }

    void updateFilters()
    {
        using C = dsp::IIR::ArrayCoefficients<float>;
        auto db = [this](const char* id) { return juce::Decibels::decibelsToGain(val(id)); };
        *eq[0].state = C::makeHighPass(sr, val("lowcut"));
        *eq[1].state = C::makeLowShelf(sr, 220.0f, 0.7f, db("warm"));
        *eq[2].state = C::makePeakFilter(sr, 3500.0f, 0.9f, db("pres"));
        *eq[3].state = C::makeHighShelf(sr, 10000.0f, 0.7f, db("air"));
        *eq[4].state = C::makeLowPass(sr, juce::jmin(val("highcut"), (float) sr * 0.45f));
    }

    double sr = 44100.0;
    float env = 0.0f;
    dsp::ProcessorDuplicator<dsp::IIR::Filter<float>, dsp::IIR::Coefficients<float>> eq[5];
    dsp::NoiseGate<float> gate;
    dsp::LinkwitzRileyFilter<float> split;
    dsp::Compressor<float> comp;
    dsp::Chorus<float> chorus;
    dsp::DelayLine<float> line { 384000 };
    dsp::Reverb reverb;
    dsp::Gain<float> gain;
    dsp::Limiter<float> limiter;
};

class Editor : public juce::AudioProcessorEditor
{
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(p)
    {
        const juce::Colour gold(0xffe8b45a);
        look.setColour(juce::Slider::rotarySliderFillColourId, gold);
        look.setColour(juce::Slider::thumbColourId, juce::Colours::white);
        look.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff4a2430));
        setLookAndFeel(&look);

        for (int i = 0; i < N; ++i)
        {
            auto* s = knobs.add(new juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
            addAndMakeVisible(s);
            links.add(new juce::AudioProcessorValueTreeState::SliderAttachment(p.state, defs[i].id, *s));
            auto* l = labels.add(new juce::Label({}, defs[i].name));
            l->setJustificationType(juce::Justification::centred);
            addAndMakeVisible(l);
        }
        int id = 1;
        for (auto& pr : presets) menu.addItem(pr.name, id++);
        menu.setTextWhenNothingSelected("Elige un preset");
        menu.onChange = [this, &p]
        {
            const int index = menu.getSelectedId() - 1;
            if (index < 0) return;
            for (int i = 0; i < N; ++i)
            {
                auto* param = p.state.getParameter(defs[i].id);
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(presets[index].v[i]));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible(menu);
        setSize(840, 380);
    }
    ~Editor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff1c0d12));
        g.setColour(juce::Colour(0xffe8b45a));
        g.setFont(juce::Font(juce::FontOptions(28.0f, juce::Font::bold)));
        g.drawText("BACHATA VOCAL PRO", 20, 12, 420, 40, juce::Justification::centredLeft);
    }
    void resized() override
    {
        menu.setBounds(getWidth() - 270, 18, 250, 30);
        for (int i = 0; i < N; ++i)
        {
            const int x = (i % 7) * 120, y = 70 + (i / 7) * 150;
            labels[i]->setBounds(x, y, 120, 22);
            knobs[i]->setBounds(x + 10, y + 24, 100, 110);
        }
    }
private:
    juce::LookAndFeel_V4 look;
    juce::ComboBox menu;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> links;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
