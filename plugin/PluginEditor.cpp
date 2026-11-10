#include "PluginEditor.h"

namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
const juce::Colour kInk    { 0xffeef0f5 };
const juce::Colour kInkDim { 0xff8f97a6 };

juce::Font font(float size, bool bold = false, float kerning = 0.f) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain).withKerningFactor(kerning));
}

constexpr int kW = 960, kH = 800;

} // namespace

// =============================================================================================
Palette Palette::forAlgorithm(int algo) {
    if (algo == nordhall::NaturalHall)   // cool, clear, honest
        return { juce::Colour(0xff8fd3ff), juce::Colour(0xff3ee6c1), juce::Colour(0xff5fe0d0),
                 juce::Colour(0xff121a20), juce::Colour(0xff0a0e12) };
    // vintage: ember, dusk, nostalgia
    return { juce::Colour(0xffffb35c), juce::Colour(0xffff5e8a), juce::Colour(0xffffa94d),
             juce::Colour(0xff1d1418), juce::Colour(0xff0e0b0d) };
}

NordhallLook::NordhallLook() {
    setPalette(Palette::forAlgorithm(0));
}

void NordhallLook::setPalette(const Palette& p) {
    pal = p;
    setColour(juce::ComboBox::backgroundColourId, juce::Colours::white.withAlpha(0.05f));
    setColour(juce::ComboBox::outlineColourId, juce::Colours::white.withAlpha(0.12f));
    setColour(juce::ComboBox::textColourId, kInk);
    setColour(juce::ComboBox::arrowColourId, p.accent);
    setColour(juce::PopupMenu::backgroundColourId, p.bgTop.brighter(0.08f));
    setColour(juce::PopupMenu::textColourId, kInk);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, p.accent.withAlpha(0.3f));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::TooltipWindow::backgroundColourId, p.bgTop.brighter(0.15f));
    setColour(juce::TooltipWindow::textColourId, kInk);
}

void NordhallLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, juce::Slider& s) {
    const auto b = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h);
    const float radius = juce::jmin(b.getWidth(), b.getHeight()) * 0.5f - 4.f;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float track = juce::jmax(2.5f, radius * 0.09f);
    const bool hover = s.isMouseOverOrDragging();

    // soft halo that grows with the value – a knob that is "up" literally glows more
    const float haloR = juce::jmin(b.getWidth(), b.getHeight()) * 0.5f;   // stays inside bounds: no square edges
    g.setGradientFill(juce::ColourGradient(pal.accent.withAlpha(0.10f + 0.18f * pos), c.x, c.y,
                                           pal.accent.withAlpha(0.f), c.x + haloR, c.y, true));
    g.fillEllipse(c.x - haloR, c.y - haloR, haloR * 2, haloR * 2);

    // body
    const float bodyR = radius - track * 1.6f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b2e36), c.x, c.y - bodyR,
                                           juce::Colour(0xff121318), c.x, c.y + bodyR, false));
    g.fillEllipse(c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
    g.setColour(juce::Colours::white.withAlpha(hover ? 0.16f : 0.08f));
    g.drawEllipse(c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2, 1.f);

    // track + value arc (with glow)
    juce::Path bg;
    bg.addCentredArc(c.x, c.y, radius, radius, 0.f, startAngle, endAngle, true);
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.strokePath(bg, juce::PathStrokeType(track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (pos > 0.001f) {
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, radius, radius, 0.f, startAngle, angle, true);
        g.setColour(pal.accent.withAlpha(0.22f));
        g.strokePath(arc, juce::PathStrokeType(track * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill(juce::ColourGradient(pal.warm, c.x - radius, c.y + radius,
                                               pal.cool, c.x + radius, c.y - radius, false));
        g.strokePath(arc, juce::PathStrokeType(track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // pointer
    const auto tip = c.getPointOnCircumference(bodyR * 0.72f, angle);
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.fillEllipse(tip.x - 2.6f, tip.y - 2.6f, 5.2f, 5.2f);
}

void NordhallLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                        bool highlighted, bool) {
    auto r = b.getLocalBounds().toFloat().reduced(1.f);
    const float rad = r.getHeight() * 0.5f;
    if (b.getToggleState()) {
        g.setGradientFill(juce::ColourGradient(pal.warm.withAlpha(0.32f), r.getX(), r.getY(),
                                               pal.cool.withAlpha(0.22f), r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle(r, rad);
        g.setColour(pal.accent.withAlpha(0.9f));
        g.drawRoundedRectangle(r, rad, 1.3f);
    } else {
        g.setColour(juce::Colours::white.withAlpha(highlighted ? 0.07f : 0.03f));
        g.fillRoundedRectangle(r, rad);
        g.setColour(juce::Colours::white.withAlpha(0.13f));
        g.drawRoundedRectangle(r, rad, 1.f);
    }
}

void NordhallLook::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    auto r = b.getLocalBounds().reduced(10, 4);
    const auto lines = juce::StringArray::fromLines(b.getButtonText());
    const bool on = b.getToggleState();
    g.setColour(on ? kInk : kInkDim);
    g.setFont(font(13.5f, true, 0.12f));
    g.drawText(lines[0].toUpperCase(), r.removeFromTop(r.getHeight() / 2 + 2), juce::Justification::centredBottom);
    if (lines.size() > 1) {
        g.setColour((on ? pal.accent : kInkDim).withAlpha(on ? 0.95f : 0.6f));
        g.setFont(font(11.5f));
        g.drawText(lines[1], r, juce::Justification::centredTop);
    }
}

juce::Font NordhallLook::getComboBoxFont(juce::ComboBox&) { return font(15.f, false, 0.03f); }
juce::Font NordhallLook::getPopupMenuFont() { return font(15.f); }

// =============================================================================================
Knob::Knob(juce::AudioProcessorValueTreeState& apvts, const juce::String& id,
           const juce::String& feel, const juce::String& tech, bool isBig)
    : feeling(feel), technical(tech), big(isBig), param(apvts.getParameter(id)) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters(juce::degreesToRadians(225.f), juce::degreesToRadians(495.f), true);
    slider.setMouseDragSensitivity(isBig ? 260 : 200);
    slider.setVelocityBasedMode(false);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible(slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, id, slider);
    if (param != nullptr) {
        slider.setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
        slider.setTooltip(technical + "  -  double-click to reset");
    }
}

void Knob::resized() {
    auto r = getLocalBounds();
    r.removeFromTop(big ? 26 : 20);
    r.removeFromBottom(big ? 36 : 30);
    const int side = juce::jmin(r.getWidth(), r.getHeight());
    slider.setBounds(r.withSizeKeepingCentre(side, side));
}

void Knob::paint(juce::Graphics& g) {
    auto r = getLocalBounds();
    g.setColour(kInk);
    g.setFont(font(big ? 15.f : 12.f, true, big ? 0.22f : 0.18f));
    g.drawText(feeling, r.removeFromTop(big ? 26 : 20), juce::Justification::centred);

    auto bottom = r.removeFromBottom(big ? 36 : 30);
    const juce::String value = slider.getTextFromValue(slider.getValue());
    auto* lnf = dynamic_cast<NordhallLook*>(&getLookAndFeel());
    g.setColour(lnf != nullptr ? lnf->pal.accent : kInk);
    g.setFont(font(big ? 15.f : 12.5f, false));
    g.drawText(value, bottom.removeFromTop(big ? 19 : 16), juce::Justification::centred);
    g.setColour(kInkDim.withAlpha(0.8f));
    g.setFont(font(big ? 11.f : 10.f, false, 0.06f));
    g.drawText(technical.toLowerCase(), bottom, juce::Justification::centredTop);
}

// =============================================================================================
SpaceView::SpaceView(NordhallProcessor& pr) : proc(pr), pal(Palette::forAlgorithm(0)) {
    particles.reserve(1200);
    ripples.reserve(32);
    setInterceptsMouseClicks(false, false);
}

void SpaceView::spawn(float energy) {
    const float size01 = juce::jmap(p.size, 0.3f, 1.5f, 0.f, 1.f);
    const float d = p.diffusion;

    // Low diffusion = distinct rays (discrete echoes). High diffusion = an even cloud.
    float angle = rng.nextFloat() * kTwoPi;
    const int rays = 7;
    const float rayAngle = std::round(angle / kTwoPi * rays) / rays * kTwoPi;
    angle = rayAngle + (angle - rayAngle) * d;

    const float speed = (0.14f + 0.62f * size01) * (0.45f + rng.nextFloat() * 0.9f) * (0.8f + energy);
    const float life = juce::jlimit(0.45f, 7.f, p.decaySec * 0.75f) * (0.55f + 0.9f * rng.nextFloat());

    // colour: warmth pulls toward warm, air toward cool/bright
    const float bias = juce::jlimit(0.f, 1.f, 0.5f + (p.highMult - 0.5f) * 0.9f - (p.bassMult - 1.f) * 0.35f);
    const float hue = juce::jlimit(0.f, 1.f, bias + (rng.nextFloat() - 0.5f) * 0.7f);

    const float r0 = 0.015f + 0.06f * rng.nextFloat();
    Particle q;
    q.x = std::cos(angle) * r0;
    q.y = std::sin(angle) * r0;
    q.vx = std::cos(angle) * speed;
    q.vy = std::sin(angle) * speed;
    q.age = -p.preDelayMs / 1000.f * (0.8f + 0.4f * rng.nextFloat());   // pre-delay: born late
    q.life = life;
    q.size = 0.9f + 2.6f * rng.nextFloat() * rng.nextFloat();
    q.phase = rng.nextFloat() * kTwoPi;
    q.hue = hue;
    particles.push_back(q);
}

void SpaceView::advance(float dt) {
    p = proc.readParams();
    mix = proc.apvts.getRawParameterValue("mix")->load() / 100.f;
    time += dt;

    const float in = simulatedInput >= 0.f ? simulatedInput : proc.inputLevel.load();
    const float lvl = juce::jlimit(0.f, 1.f, std::sqrt(in) * 1.6f);
    fastEnv = juce::jmax(lvl, fastEnv * std::exp(-dt * 10.f));
    slowEnv += (lvl - slowEnv) * (1.f - std::exp(-dt * 1.5f));
    glow += (lvl - glow) * (1.f - std::exp(-dt / juce::jlimit(0.3f, 4.f, p.decaySec * 0.4f)));

    // onset -> early reflection ripple
    if (fastEnv > 0.08f && fastEnv > slowEnv * 1.8f && (ripples.empty() || ripples.back().r > 0.12f)) {
        const float early = juce::Decibels::decibelsToGain(p.earlyLevelDb, -60.f);
        if (early > 0.01f) ripples.push_back({ 0.02f, juce::jlimit(0.f, 0.6f, early * 0.8f * fastEnv + 0.1f), false });

        // schedule the echoes of this onset: each repeat re-excites the room
        const float send = juce::Decibels::decibelsToGain(p.echoSendDb, -60.f)
                         + juce::Decibels::decibelsToGain(p.echoDirectDb, -60.f);
        if (send > 0.01f && pendingEchoes.size() < 24) {
            float amp = juce::jmin(1.f, send) * fastEnv;
            for (int k = 1; k <= 8 && amp > 0.03f; ++k, amp *= juce::jmax(0.05f, p.echoFeedback))
                pendingEchoes.push_back({ time + k * p.echoTimeMs / 1000.f, amp });
        }
    }

    for (auto it = pendingEchoes.begin(); it != pendingEchoes.end();) {
        if (it->due <= time) {
            ripples.push_back({ 0.02f, juce::jlimit(0.f, 0.7f, 0.15f + it->amp), true });
            const int burst = (int)(140.f * it->amp);
            for (int n = 0; n < burst && particles.size() < 1100; ++n) spawn(it->amp);
            it = pendingEchoes.erase(it);
        } else {
            ++it;
        }
    }

    // births: a gentle idle drizzle so the room never looks dead, more with signal
    spawnAcc += (5.f + 1100.f * lvl * lvl) * dt;
    while (spawnAcc >= 1.f) {
        spawnAcc -= 1.f;
        if (particles.size() < 1100) spawn(lvl);
    }

    const float wobAmp = p.modDepth * 0.9f;
    const float wobRate = p.modRateHz * kTwoPi;
    const float drag = std::exp(-dt * (0.15f + 0.45f * (1.f - p.diffusion)));
    for (auto& q : particles) {
        q.age += dt;
        if (q.age < 0.f) continue;
        const float w = wobAmp * std::sin(q.phase + time * wobRate);
        q.x += (q.vx - q.vy * w) * dt;
        q.y += (q.vy + q.vx * w) * dt;
        q.vx *= drag;
        q.vy *= drag;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
                                   [](const Particle& q) { return q.age > q.life; }), particles.end());

    const float rippleSpeed = 0.9f + 1.2f * juce::jmap(p.size, 0.3f, 1.5f, 0.f, 1.f);
    for (auto& r : ripples) { r.r += rippleSpeed * dt; r.alpha *= std::exp(-dt * 2.2f); }
    ripples.erase(std::remove_if(ripples.begin(), ripples.end(),
                                 [](const Ripple& r) { return r.alpha < 0.01f || r.r > 2.5f; }), ripples.end());
}

float SpaceView::rtAt(float hz) const {
    const float lo = 1.f / (1.f + (hz / p.bassXoverHz) * (hz / p.bassXoverHz));
    const float x = hz / p.highXoverHz;
    const float hi = (x * x) / (1.f + x * x);
    const float mult = p.bassMult * lo + p.highMult * hi + 1.f * juce::jmax(0.f, 1.f - lo - hi);
    // output EQ steepens the visible ends a little
    const float lc = hz / p.lowCutHz, hc = p.highCutHz / hz;
    const float eq = (lc * lc / (1.f + lc * lc)) * (hc * hc / (1.f + hc * hc));
    return p.decaySec * mult * (0.25f + 0.75f * eq);
}

juce::String SpaceView::moodText() const {
    const float t = p.decaySec;
    const juce::String scale = t < 0.7f ? "intimate" : t < 1.5f ? "roomy" : t < 3.f ? "spacious" : t < 7.f ? "vast" : "endless";
    const juce::String tone = (p.bassMult > 1.35f && p.highMult < 0.45f) || p.highCutHz < 5000.f ? "dark"
                            : p.highMult > 0.72f ? "airy" : p.bassMult < 0.85f ? "light" : "warm";
    const juce::String motion = p.modDepth > 0.62f ? "dreamy" : p.modDepth > 0.28f ? "alive" : "still";
    const juce::String dot = juce::String::fromUTF8("  \xc2\xb7  ");
    juce::String s = scale + dot + tone + dot + motion;
    if (p.echoSendDb > -40.f || p.echoDirectDb > -40.f) s << dot << (p.echoFeedback > 0.5f ? "haunted" : "echoing");
    if (p.preDelayMs > 90.f) s << dot << "distant";
    else if (p.preDelayMs < 8.f) s << dot << "close";
    return s;
}

void SpaceView::drawDecayCurve(juce::Graphics& g, juce::Rectangle<float> r) {
    const float fLo = 20.f, fHi = 20000.f;
    const float maxRt = juce::jmax(1.f, p.decaySec * juce::jmax(p.bassMult, 1.f, p.highMult) * 1.15f);
    juce::Path line, fill;
    const int steps = 120;
    for (int i = 0; i <= steps; ++i) {
        const float u = (float)i / steps;
        const float hz = fLo * std::pow(fHi / fLo, u);
        const float x = r.getX() + u * r.getWidth();
        const float y = r.getBottom() - juce::jlimit(0.f, 1.f, rtAt(hz) / maxRt) * r.getHeight();
        if (i == 0) { line.startNewSubPath(x, y); fill.startNewSubPath(x, r.getBottom()); }
        else line.lineTo(x, y);
        fill.lineTo(x, y);
    }
    fill.lineTo(r.getRight(), r.getBottom());
    fill.closeSubPath();

    g.setColour(juce::Colours::black.withAlpha(0.38f));
    g.fillRoundedRectangle(r.expanded(12.f, 20.f).withTrimmedBottom(-2.f), 10.f);

    g.setGradientFill(juce::ColourGradient(pal.warm.withAlpha(0.16f), r.getX(), r.getY(),
                                           pal.cool.withAlpha(0.10f), r.getRight(), r.getY(), false));
    g.fillPath(fill);
    g.setGradientFill(juce::ColourGradient(pal.warm.withAlpha(0.85f), r.getX(), r.getY(),
                                           pal.cool.withAlpha(0.85f), r.getRight(), r.getY(), false));
    g.strokePath(line, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved));

    g.setFont(font(10.f, false, 0.08f));
    g.setColour(kInkDim.withAlpha(0.7f));
    for (float hz : { 100.f, 1000.f, 10000.f }) {
        const float x = r.getX() + std::log(hz / fLo) / std::log(fHi / fLo) * r.getWidth();
        g.drawVerticalLine((int)x, r.getBottom() - 4.f, r.getBottom());
        g.drawText(hz >= 1000.f ? juce::String((int)(hz / 1000)) + "k" : juce::String((int)hz),
                   juce::Rectangle<float>(x - 20.f, r.getBottom() + 1.f, 40.f, 12.f), juce::Justification::centred);
    }
    g.drawText("decay across the spectrum", r.withHeight(12.f).translated(0.f, -14.f), juce::Justification::left);
}

void SpaceView::paint(juce::Graphics& g) {
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre().translated(0.f, -b.getHeight() * 0.06f);
    const float corner = 18.f;

    juce::Path clip;
    clip.addRoundedRectangle(b, corner);
    g.saveState();
    g.reduceClipRegion(clip);

    // sky
    g.setGradientFill(juce::ColourGradient(pal.bgTop.brighter(0.12f + 0.25f * glow * mix), c.x, c.y,
                                           pal.bgBottom, b.getRight(), b.getBottom(), true));
    g.fillRect(b);

    // breathing core
    const float coreR = b.getHeight() * (0.25f + 0.45f * glow) * (0.7f + 0.3f * p.size);
    g.setGradientFill(juce::ColourGradient(pal.warm.withAlpha(0.10f + 0.30f * glow * mix), c.x, c.y,
                                           pal.warm.withAlpha(0.f), c.x + coreR, c.y, true));
    g.fillEllipse(c.x - coreR, c.y - coreR, coreR * 2, coreR * 2);

    const float sx = b.getWidth() * 0.46f * (0.55f + 0.3f * p.width);
    const float sy = b.getHeight() * 0.48f;

    // early reflections: expanding rings
    for (const auto& r : ripples) {
        g.setColour((r.echo ? pal.warm : pal.cool).withAlpha(r.alpha * 0.7f));
        g.drawEllipse(c.x - r.r * sx, c.y - r.r * sy, r.r * sx * 2, r.r * sy * 2, r.echo ? 1.8f : 1.2f);
    }

    // late tail: particles
    const float bright = juce::jlimit(0.25f, 1.f, juce::Decibels::decibelsToGain(p.lateLevelDb, -60.f));
    for (const auto& q : particles) {
        if (q.age < 0.f) continue;
        const float t = q.age / q.life;
        const float fadeIn = juce::jmin(1.f, q.age * 12.f);
        const float a = fadeIn * (1.f - t) * (1.f - t) * bright * (0.35f + 0.65f * mix);
        if (a < 0.01f) continue;
        const auto col = pal.warm.interpolatedWith(pal.cool, q.hue)
                             .interpolatedWith(juce::Colours::white, juce::jlimit(0.f, 0.5f, (p.highMult - 0.45f) * 0.6f));
        const float px = c.x + q.x * sx, py = c.y + q.y * sy;
        const float s = q.size * (1.f + 0.6f * t);
        g.setColour(col.withAlpha(a * 0.18f));
        g.fillEllipse(px - s * 3.f, py - s * 3.f, s * 6.f, s * 6.f);
        g.setColour(col.withAlpha(juce::jmin(1.f, a * 1.1f)));
        g.fillEllipse(px - s * 0.5f, py - s * 0.5f, s, s);
    }

    // vignette
    g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, c.x, c.y,
                                           juce::Colours::black.withAlpha(0.55f), b.getX(), b.getY(), true));
    g.fillRect(b);

    // words
    auto text = b.reduced(22.f, 16.f);
    g.setColour(kInk.withAlpha(0.88f));
    g.setFont(font(24.f, false, 0.04f));
    g.drawText(moodText(), text.removeFromTop(30.f), juce::Justification::left);

    g.setFont(font(40.f, true));
    g.setColour(kInk.withAlpha(0.2f));
    const juce::String rt = p.decaySec < 10.f ? juce::String(p.decaySec, 1) + " s" : juce::String((int)p.decaySec) + " s";
    g.drawText(rt, b.reduced(22.f, 10.f).removeFromTop(48.f), juce::Justification::right);

    drawDecayCurve(g, juce::Rectangle<float>(b.getX() + 24.f, b.getBottom() - 74.f, b.getWidth() * 0.34f, 48.f));

    g.restoreState();
    g.setColour(juce::Colours::white.withAlpha(0.07f));
    g.drawRoundedRectangle(b.reduced(0.5f), corner, 1.f);
}

// =============================================================================================
NordhallEditor::NordhallEditor(NordhallProcessor& p)
    : AudioProcessorEditor(p), proc(p), space(p) {
    setLookAndFeel(&look);

    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem(proc.getProgramName(i), i + 1);
    presetBox.setSelectedItemIndex(proc.getCurrentProgram(), juce::dontSendNotification);
    presetBox.setJustificationType(juce::Justification::centred);
    presetBox.onChange = [this] {
        const int i = presetBox.getSelectedItemIndex();
        if (i >= 0 && i != proc.getCurrentProgram()) proc.setCurrentProgram(i);
        lastProgram = i;
    };
    addAndMakeVisible(presetBox);

    vintageBtn.setButtonText("Vintage Hall\nwarm, swirling, nostalgic");
    naturalBtn.setButtonText("Natural Hall\nopen, honest, real");
    vintageBtn.setTooltip("Inspired by the classic 80s/90s digital halls: lush random modulation, soft dense tail.");
    naturalBtn.setTooltip("Inspired by modern high-end halls: realistic early reflections, almost no audible modulation.");
    for (auto* b : { &vintageBtn, &naturalBtn }) {
        b->setClickingTogglesState(false);
        addAndMakeVisible(b);
    }
    auto setAlgo = [this](int a) {
        if (auto* prm = proc.apvts.getParameter("algorithm")) prm->setValueNotifyingHost(prm->convertTo0to1((float)a));
    };
    vintageBtn.onClick = [setAlgo] { setAlgo(0); };
    naturalBtn.onClick = [setAlgo] { setAlgo(1); };

    auto& s = proc.apvts;
    bigKnobs.add(new Knob(s, "size",      "SPACE",    "Size", true));
    bigKnobs.add(new Knob(s, "decay",     "TIME",     "Decay", true));
    bigKnobs.add(new Knob(s, "predelay",  "DISTANCE", "Pre-delay", true));
    bigKnobs.add(new Knob(s, "diffusion", "BLOOM",    "Diffusion", true));
    bigKnobs.add(new Knob(s, "moddepth",  "MOTION",   "Mod depth", true));
    bigKnobs.add(new Knob(s, "mix",       "BLEND",    "Dry / wet mix", true));

    smallKnobs.add(new Knob(s, "bassmult",  "WARMTH",   "Bass decay x", false));
    smallKnobs.add(new Knob(s, "bassxover", "BODY",     "Bass crossover", false));
    smallKnobs.add(new Knob(s, "highmult",  "AIR",      "Treble decay x", false));
    smallKnobs.add(new Knob(s, "highxover", "SHINE",    "Treble crossover", false));
    smallKnobs.add(new Knob(s, "modrate",   "DRIFT",    "Mod rate", false));
    smallKnobs.add(new Knob(s, "early",     "WALLS",    "Early level", false));
    smallKnobs.add(new Knob(s, "late",      "TAIL",     "Late level", false));
    smallKnobs.add(new Knob(s, "width",     "EMBRACE",  "Stereo width", false));
    smallKnobs.add(new Knob(s, "lowcut",    "CLARITY",  "Low cut", false));
    smallKnobs.add(new Knob(s, "highcut",   "SOFTNESS", "High cut", false));
    echoKnobs.add(new Knob(s, "echotime",     "ECHO",      "Echo time", false));
    echoKnobs.add(new Knob(s, "echofeedback", "REPEATS",   "Feedback", false));
    echoKnobs.add(new Knob(s, "echotone",     "PATINA",    "Echo tone", false));
    echoKnobs.add(new Knob(s, "echospread",   "WANDER",    "Ping-pong", false));
    echoKnobs.add(new Knob(s, "echosend",     "INTO ROOM", "Echo -> reverb", false));
    echoKnobs.add(new Knob(s, "echodirect",   "DIRECT",    "Echo heard dry", false));
    for (auto* k : bigKnobs) addAndMakeVisible(k);
    for (auto* k : smallKnobs) addAndMakeVisible(k);
    for (auto* k : echoKnobs) addAndMakeVisible(k);

    addAndMakeVisible(space);
    syncFromProcessor();
    space.advance(0.f);

    setSize(kW, kH);
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimerHz(60);
}

NordhallEditor::~NordhallEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void NordhallEditor::syncFromProcessor() {
    const int algo = (int)proc.apvts.getRawParameterValue("algorithm")->load();
    if (algo != lastAlgo) {
        lastAlgo = algo;
        const auto pal = Palette::forAlgorithm(algo);
        look.setPalette(pal);
        space.setPalette(pal);
        vintageBtn.setToggleState(algo == 0, juce::dontSendNotification);
        naturalBtn.setToggleState(algo == 1, juce::dontSendNotification);
        repaint();
        for (auto* k : bigKnobs) k->repaint();
        for (auto* k : smallKnobs) k->repaint();
        for (auto* k : echoKnobs) k->repaint();
    }
    const int prog = proc.getCurrentProgram();
    if (prog != lastProgram) {
        lastProgram = prog;
        presetBox.setSelectedItemIndex(prog, juce::dontSendNotification);
    }
}

void NordhallEditor::timerCallback() {
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float)juce::jlimit(0.0, 0.1, (now - lastTime) / 1000.0);
    lastTime = now;
    syncFromProcessor();
    space.advance(dt);
    space.repaint();
}

void NordhallEditor::advanceForSnapshot(float seconds, float level) {
    const float dt = 1.f / 60.f;
    float t = 0.f;
    while (t < seconds) {
        // phrases: 0.25 s of sound every 0.9 s, fading over time
        const float ph = std::fmod(t, 0.9f);
        space.simulatedInput = ph < 0.25f ? level * (1.f - 0.35f * ph / 0.25f) : 0.002f;
        syncFromProcessor();
        space.advance(dt);
        t += dt;
    }
}

void NordhallEditor::paint(juce::Graphics& g) {
    const auto& pal = look.pal;
    g.setGradientFill(juce::ColourGradient(pal.bgTop, 0.f, 0.f, pal.bgBottom, 0.f, (float)getHeight(), false));
    g.fillAll();

    // logo
    auto header = getLocalBounds().removeFromTop(64).reduced(24, 0);
    g.setColour(kInk);
    g.setFont(font(24.f, true, 0.42f));
    g.drawText("NORDHALL", header.removeFromLeft(260).withTrimmedBottom(10), juce::Justification::centredLeft);
    g.setColour(kInkDim);
    g.setFont(font(10.5f, false, 0.25f));
    g.drawText("REVERB  /  v0.2", juce::Rectangle<int>(24, 40, 260, 14), juce::Justification::centredLeft);

    // section captions + divider
    auto caption = [&](const juce::String& t, int y) {
        g.setColour(kInkDim.withAlpha(0.7f));
        g.setFont(font(10.f, true, 0.35f));
        g.drawText(t, 24, y, 300, 14, juce::Justification::centredLeft);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.drawHorizontalLine(y + 7, 24.f + 12.f + font(10.f, true, 0.35f).getStringWidthFloat(t) + 8.f, (float)getWidth() - 24.f);
    };
    caption("THE ROOM", 334);
    caption("COLOUR  &  SHAPE", 524);
    caption("ECHOES  INTO  THE  ROOM", 654);
}

void NordhallEditor::resized() {
    auto r = getLocalBounds();
    auto header = r.removeFromTop(64).reduced(24, 12);
    naturalBtn.setBounds(header.removeFromRight(190));
    header.removeFromRight(8);
    vintageBtn.setBounds(header.removeFromRight(190));
    header.removeFromRight(16);
    presetBox.setBounds(header.removeFromRight(220).withSizeKeepingCentre(220, 32));

    r.reduce(24, 0);
    space.setBounds(r.removeFromTop(262));

    r.removeFromTop(26);
    auto bigRow = r.removeFromTop(170);
    const int bw = bigRow.getWidth() / bigKnobs.size();
    for (auto* k : bigKnobs) k->setBounds(bigRow.removeFromLeft(bw).reduced(6, 0));

    r.removeFromTop(18);
    auto smallRow = r.removeFromTop(112);
    const int sw = smallRow.getWidth() / smallKnobs.size();
    for (auto* k : smallKnobs) k->setBounds(smallRow.removeFromLeft(sw).reduced(2, 0));

    r.removeFromTop(18);
    auto echoRow = r.removeFromTop(112).withSizeKeepingCentre(sw * echoKnobs.size(), 112);
    for (auto* k : echoKnobs) k->setBounds(echoRow.removeFromLeft(sw).reduced(2, 0));
}
