#include "Score.h"
#include "SoundMatch.h"
#include <map>
#include <set>
#include <array>
#include <cmath>

namespace rs::score
{

// =============================================================================
//  Glyphs: drawn from simple shapes, sized in staff spaces (sp)
// =============================================================================
namespace
{
    constexpr float headW = 1.18f;   // notehead width in sp

    void addStroke (juce::Path& out, const juce::Path& centreLine, float width)
    {
        juce::Path stroked;
        juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroked, centreLine);
        out.addPath (stroked);
    }

    // a path built in sp units around (ox, oy)
    struct G
    {
        float ox, oy, sp;
        juce::Point<float> p (float x, float y) const { return { ox + x * sp, oy + y * sp }; }
    };

    juce::Path noteHead (float x, float y, float sp, int base, bool cross)
    {
        juce::Path p;
        if (cross)
        {
            juce::Path l;
            l.startNewSubPath (x + 0.1f * sp, y - 0.45f * sp); l.lineTo (x + 1.05f * sp, y + 0.45f * sp);
            l.startNewSubPath (x + 0.1f * sp, y + 0.45f * sp); l.lineTo (x + 1.05f * sp, y - 0.45f * sp);
            addStroke (p, l, 0.16f * sp);
            return p;
        }
        const float w = (base >= 32 ? 1.5f : headW) * sp, h = 0.86f * sp;
        juce::Path outer;
        outer.addEllipse (-w / 2, -h / 2, w, h);
        if (base < 32) outer.applyTransform (juce::AffineTransform::rotation (-0.35f));
        if (base >= 16)
        {
            // hollow: half notes a slanted slot, whole notes a rounder one
            juce::Path inner;
            if (base >= 32) { inner.addEllipse (-w * 0.2f, -h * 0.36f, w * 0.4f, h * 0.72f); inner.applyTransform (juce::AffineTransform::rotation (0.9f)); }
            else            { inner.addEllipse (-w * 0.42f, -h * 0.22f, w * 0.84f, h * 0.44f); inner.applyTransform (juce::AffineTransform::rotation (-0.35f)); }
            outer.addPath (inner);
            outer.setUsingNonZeroWinding (false);
        }
        outer.applyTransform (juce::AffineTransform::translation (x + (base >= 32 ? 0.75f : headW / 2) * sp, y));
        return outer;
    }

    // G clef: the curl sits on the G line (y)
    juce::Path trebleClef (float x, float y, float sp)
    {
        G g { x + 1.1f * sp, y, sp };
        juce::Path body;
        body.startNewSubPath (g.p (0.18f, 0.32f));
        body.cubicTo (g.p (-0.45f, 0.42f), g.p (-0.55f, -0.55f), g.p (0.12f, -0.62f));
        body.cubicTo (g.p (1.15f, -0.70f), g.p (1.25f, 0.95f), g.p (0.15f, 1.02f));
        body.cubicTo (g.p (-1.10f, 1.10f), g.p (-1.35f, -0.35f), g.p (-0.35f, -1.30f));
        body.cubicTo (g.p (0.35f, -1.95f), g.p (0.75f, -2.55f), g.p (0.60f, -3.55f));
        body.cubicTo (g.p (0.52f, -4.15f), g.p (0.05f, -4.20f), g.p (-0.05f, -3.55f));
        body.cubicTo (g.p (-0.15f, -2.80f), g.p (0.05f, -1.00f), g.p (0.30f, 1.60f));
        body.cubicTo (g.p (0.42f, 2.40f), g.p (0.10f, 2.75f), g.p (-0.35f, 2.55f));
        juce::Path out;
        addStroke (out, body, 0.17f * sp);
        // the thick outer bow of the curl
        juce::Path bow;
        bow.startNewSubPath (g.p (0.30f, -0.66f));
        bow.cubicTo (g.p (1.05f, -0.55f), g.p (1.12f, 0.80f), g.p (0.15f, 0.98f));
        addStroke (out, bow, 0.30f * sp);
        juce::Path bow2;
        bow2.startNewSubPath (g.p (-0.25f, 1.02f));
        bow2.cubicTo (g.p (-1.05f, 0.85f), g.p (-1.10f, -0.40f), g.p (-0.30f, -1.30f));
        addStroke (out, bow2, 0.28f * sp);
        out.addEllipse (g.p (-0.62f, 2.20f).x, g.p (-0.62f, 2.20f).y, 0.52f * sp, 0.52f * sp);
        return out;
    }

    // F clef: the dot sits on the F line (y)
    juce::Path bassClef (float x, float y, float sp)
    {
        G g { x + 0.3f * sp, y, sp };
        juce::Path out;
        out.addEllipse (g.p (-0.05f, -0.32f).x, g.p (-0.05f, -0.32f).y, 0.64f * sp, 0.64f * sp);
        juce::Path c;
        c.startNewSubPath (g.p (0.05f, -0.35f));
        c.cubicTo (g.p (0.35f, -1.10f), g.p (2.25f, -1.25f), g.p (2.35f, 0.05f));
        addStroke (out, c, 0.22f * sp);
        juce::Path c2;
        c2.startNewSubPath (g.p (2.35f, 0.0f));
        c2.cubicTo (g.p (2.40f, 1.30f), g.p (1.30f, 2.30f), g.p (0.05f, 2.85f));
        addStroke (out, c2, 0.30f * sp);
        juce::Path c3;
        c3.startNewSubPath (g.p (1.75f, 1.55f));
        c3.cubicTo (g.p (1.20f, 2.15f), g.p (0.60f, 2.55f), g.p (0.05f, 2.85f));
        addStroke (out, c3, 0.14f * sp);
        for (float dy : { -0.5f, 0.5f }) out.addEllipse (g.p (2.70f, dy - 0.17f).x, g.p (2.70f, dy - 0.17f).y, 0.34f * sp, 0.34f * sp);
        return out;
    }

    juce::Path percClef (float x, float middleY, float sp)
    {
        juce::Path p;
        p.addRectangle (x + 0.6f * sp, middleY - 1.0f * sp, 0.4f * sp, 2.0f * sp);
        p.addRectangle (x + 1.4f * sp, middleY - 1.0f * sp, 0.4f * sp, 2.0f * sp);
        return p;
    }

    juce::Path accidental (int alter, float x, float y, float sp)
    {
        juce::Path out, l;
        G g { x, y, sp };
        if (alter == 1 || alter == 2)
        {
            if (alter == 2)
            {
                l.startNewSubPath (g.p (0.0f, -0.4f)); l.lineTo (g.p (0.8f, 0.4f));
                l.startNewSubPath (g.p (0.0f, 0.4f));  l.lineTo (g.p (0.8f, -0.4f));
                addStroke (out, l, 0.22f * sp);
                return out;
            }
            l.startNewSubPath (g.p (0.25f, -1.25f)); l.lineTo (g.p (0.25f, 1.15f));
            l.startNewSubPath (g.p (0.70f, -1.35f)); l.lineTo (g.p (0.70f, 1.05f));
            addStroke (out, l, 0.11f * sp);
            juce::Path bars;
            for (float dy : { -0.42f, 0.42f })
            {
                bars.startNewSubPath (g.p (-0.05f, dy + 0.12f)); bars.lineTo (g.p (1.0f, dy - 0.12f));
            }
            addStroke (out, bars, 0.24f * sp);
        }
        else if (alter == -1 || alter == -2)
        {
            for (int i = 0; i < (alter == -2 ? 2 : 1); ++i)
            {
                G h { x + i * 0.75f * sp, y, sp };
                l.clear();
                l.startNewSubPath (h.p (0.15f, -1.75f)); l.lineTo (h.p (0.15f, 0.45f));
                addStroke (out, l, 0.12f * sp);
                juce::Path b;
                b.startNewSubPath (h.p (0.15f, -0.15f));
                b.cubicTo (h.p (0.55f, -0.65f), h.p (1.10f, -0.35f), h.p (0.80f, 0.05f));
                b.cubicTo (h.p (0.62f, 0.25f), h.p (0.40f, 0.35f), h.p (0.15f, 0.45f));
                addStroke (out, b, 0.17f * sp);
            }
        }
        else
        {
            l.startNewSubPath (g.p (0.15f, -1.3f)); l.lineTo (g.p (0.15f, 0.45f));
            l.startNewSubPath (g.p (0.75f, -0.45f)); l.lineTo (g.p (0.75f, 1.3f));
            addStroke (out, l, 0.11f * sp);
            juce::Path bars;
            bars.startNewSubPath (g.p (0.15f, -0.22f)); bars.lineTo (g.p (0.75f, -0.42f));
            bars.startNewSubPath (g.p (0.15f, 0.42f));  bars.lineTo (g.p (0.75f, 0.22f));
            addStroke (out, bars, 0.24f * sp);
        }
        return out;
    }
    float accidentalWidth (int alter) { return alter == -2 ? 1.75f : alter == 2 ? 1.0f : 1.05f; }

    // rests: x = left edge, middleY = the staff's middle line
    juce::Path restGlyph (int base, float x, float middleY, float sp)
    {
        juce::Path out;
        G g { x, middleY, sp };
        if (base >= 32) { out.addRectangle (x, middleY - 1.0f * sp, 1.2f * sp, 0.5f * sp); return out; }   // hangs from the 4th line
        if (base >= 16) { out.addRectangle (x, middleY - 0.5f * sp, 1.2f * sp, 0.5f * sp); return out; }   // sits on the middle line
        if (base >= 8)
        {
            juce::Path z;
            z.startNewSubPath (g.p (0.20f, -1.55f)); z.lineTo (g.p (0.75f, -0.85f));
            addStroke (out, z, 0.14f * sp);
            juce::Path z2;
            z2.startNewSubPath (g.p (0.75f, -0.85f)); z2.lineTo (g.p (0.25f, -0.15f));
            addStroke (out, z2, 0.34f * sp);
            juce::Path z3;
            z3.startNewSubPath (g.p (0.25f, -0.15f)); z3.lineTo (g.p (0.78f, 0.55f));
            z3.cubicTo (g.p (0.30f, 0.30f), g.p (0.05f, 0.80f), g.p (0.48f, 1.35f));
            addStroke (out, z3, 0.18f * sp);
            return out;
        }
        // eighth and shorter: a slanted stem with one hook per flag
        const int hooks = base >= 4 ? 1 : base >= 2 ? 2 : 3;
        juce::Path stem;
        const float top = -0.6f, bottom = 1.0f + (hooks - 1) * 1.0f;
        stem.startNewSubPath (g.p (1.15f, top)); stem.lineTo (g.p (0.55f, bottom));
        addStroke (out, stem, 0.13f * sp);
        for (int i = 0; i < hooks; ++i)
        {
            const float yy = top + i * 1.0f;
            const float xx = 1.15f - i * 0.375f;
            out.addEllipse (g.p (xx - 0.95f, yy - 0.05f).x, g.p (xx - 0.95f, yy - 0.05f).y, 0.42f * sp, 0.42f * sp);
            juce::Path h;
            h.startNewSubPath (g.p (xx - 0.75f, yy + 0.3f));
            h.quadraticTo (g.p (xx - 0.3f, yy + 0.45f), g.p (xx, yy));
            addStroke (out, h, 0.12f * sp);
        }
        return out;
    }

    juce::Path flagGlyph (float stemX, float stemEndY, bool up, int flags, float sp)
    {
        juce::Path out;
        const float dir = up ? 1.0f : -1.0f;
        for (int i = 0; i < flags; ++i)
        {
            const float y0 = stemEndY + dir * i * 0.8f * sp;
            juce::Path f;
            f.startNewSubPath (stemX, y0);
            f.cubicTo (stemX + 0.2f * sp, y0 + dir * 0.9f * sp, stemX + 1.3f * sp, y0 + dir * 1.2f * sp, stemX + 0.95f * sp, y0 + dir * 2.6f * sp);
            addStroke (out, f, 0.2f * sp);
        }
        return out;
    }

    juce::Path tie (float x1, float x2, float y, bool below, float sp)
    {
        const float d = below ? 1.0f : -1.0f;
        const float h = juce::jlimit (0.35f, 0.9f, (x2 - x1) / sp * 0.12f) * sp;
        juce::Path p;
        p.startNewSubPath (x1, y);
        p.cubicTo (x1 + (x2 - x1) * 0.25f, y + d * h, x2 - (x2 - x1) * 0.25f, y + d * h, x2, y);
        p.cubicTo (x2 - (x2 - x1) * 0.25f, y + d * (h - 0.18f * sp), x1 + (x2 - x1) * 0.25f, y + d * (h - 0.18f * sp), x1, y);
        p.closeSubPath();
        return p;
    }

    // Krumhansl-Kessler key profiles
    const double majorProfile[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    const double minorProfile[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    int fifthsForMajorTonic (int pc)
    {
        int f = (pc * 7) % 12;     // C 0, G 1, D 2 ... F 11
        if (f > 6) f -= 12;
        if (f == 6) f = -6;        // Gb rather than F#
        return f;
    }

    const int naturalPc[7] = { 0, 2, 4, 5, 7, 9, 11 };   // C D E F G A B
    const char* const letterNames[7] = { "C", "D", "E", "F", "G", "A", "B" };

    int drumStep (int pitch, bool& cross)
    {
        cross = false;
        switch (pitch)
        {
            case 35: case 36: return 31;                       // kick: F4
            case 38: case 40: return 35;                       // snare: C5
            case 37: case 39: cross = true; return 35;         // side stick, clap
            case 42: case 46: cross = true; return 39;         // hi-hat: G5
            case 44: cross = true; return 29;                  // pedal hat: D4
            case 49: case 57: case 55: case 52: cross = true; return 40;   // crashes: A5
            case 51: case 59: case 53: cross = true; return 38;            // ride: F5
            case 48: case 50: return 37;                       // high toms: E5
            case 45: case 47: return 36;                       // mid toms: D5
            case 43: return 33;                                // floor tom: A4
            case 41: return 32;                                // low floor tom: G4
            default: cross = true; return 37;
        }
    }
}

// =============================================================================
void GraphicsCanvas::text (const juce::String& t, float x, float baseline, float size, bool bold, bool italic, bool serif, int just)
{
    const int style = (bold ? juce::Font::bold : 0) | (italic ? juce::Font::italic : 0);
    const juce::Font f (juce::FontOptions (serif ? juce::Font::getDefaultSerifFontName() : juce::Font::getDefaultSansSerifFontName(), size, style));
    g.setFont (f);
    const float w = juce::GlyphArrangement::getStringWidth (f, t);
    const float left = just < 0 ? x : just == 0 ? x - w / 2 : x - w;
    g.drawSingleLineText (t, juce::roundToInt (left), juce::roundToInt (baseline));
}

// =============================================================================
//  PDF
// =============================================================================
class PdfDocument::PageCanvas : public Canvas
{
public:
    PageCanvas (float pageH) : h (pageH) {}
    juce::String content;

    static juce::String n (float v) { return juce::String (v, 2); }

    void setColour (juce::Colour c) override
    {
        const auto rgb = n (c.getFloatRed()) + " " + n (c.getFloatGreen()) + " " + n (c.getFloatBlue());
        content << rgb << " rg " << rgb << " RG\n";
    }
    void fillPath (const juce::Path& p) override
    {
        juce::Path::Iterator it (p);
        float lx = 0, ly = 0;
        bool any = false;
        while (it.next())
        {
            switch (it.elementType)
            {
                case juce::Path::Iterator::startNewSubPath: content << n (it.x1) << " " << n (h - it.y1) << " m\n"; lx = it.x1; ly = it.y1; break;
                case juce::Path::Iterator::lineTo:          content << n (it.x1) << " " << n (h - it.y1) << " l\n"; lx = it.x1; ly = it.y1; any = true; break;
                case juce::Path::Iterator::quadraticTo:
                {
                    const float c1x = lx + 2.0f / 3.0f * (it.x1 - lx), c1y = ly + 2.0f / 3.0f * (it.y1 - ly);
                    const float c2x = it.x2 + 2.0f / 3.0f * (it.x1 - it.x2), c2y = it.y2 + 2.0f / 3.0f * (it.y1 - it.y2);
                    content << n (c1x) << " " << n (h - c1y) << " " << n (c2x) << " " << n (h - c2y) << " " << n (it.x2) << " " << n (h - it.y2) << " c\n";
                    lx = it.x2; ly = it.y2; any = true; break;
                }
                case juce::Path::Iterator::cubicTo:
                    content << n (it.x1) << " " << n (h - it.y1) << " " << n (it.x2) << " " << n (h - it.y2) << " " << n (it.x3) << " " << n (h - it.y3) << " c\n";
                    lx = it.x3; ly = it.y3; any = true; break;
                case juce::Path::Iterator::closePath: content << "h\n"; break;
                default: break;
            }
        }
        if (any) content << (p.isUsingNonZeroWinding() ? "f\n" : "f*\n");
    }
    void fillRect (juce::Rectangle<float> r) override
    {
        content << n (r.getX()) << " " << n (h - r.getBottom()) << " " << n (r.getWidth()) << " " << n (r.getHeight()) << " re f\n";
    }
    void line (float x1, float y1, float x2, float y2, float w) override
    {
        content << n (w) << " w " << n (x1) << " " << n (h - y1) << " m " << n (x2) << " " << n (h - y2) << " l S\n";
    }
    void text (const juce::String& t, float x, float baseline, float size, bool bold, bool italic, bool serif, int just) override
    {
        const int style = (bold ? juce::Font::bold : 0) | (italic ? juce::Font::italic : 0);
        const juce::Font f (juce::FontOptions (serif ? juce::Font::getDefaultSerifFontName() : juce::Font::getDefaultSansSerifFontName(), size, style));
        const float w = juce::GlyphArrangement::getStringWidth (f, t);
        const float left = just < 0 ? x : just == 0 ? x - w / 2 : x - w;
        const int font = (serif ? 5 : 1) + (bold ? 1 : 0) + (italic ? 2 : 0);   // F1..F8, see save()
        juce::String s;
        for (auto c : t)
        {
            if (c == '(' || c == ')' || c == '\\') s << "\\" << juce::String::charToString (c);
            else if (c >= 32 && c < 256) s << juce::String::charToString (c);
            else s << "?";
        }
        content << "BT /F" << font << " " << n (size) << " Tf " << n (left) << " " << n (h - baseline) << " Td (" << s << ") Tj ET\n";
    }
private:
    float h;
};

PdfDocument::PdfDocument (float pageWidthPt, float pageHeightPt) : w (pageWidthPt), h (pageHeightPt) {}
PdfDocument::~PdfDocument() = default;

Canvas& PdfDocument::newPage()
{
    pages.push_back (std::make_unique<PageCanvas> (h));
    pages.back()->content << "1 J 1 j\n";
    return *pages.back();
}

bool PdfDocument::save (const juce::File& file, const juce::String& title) const
{
    juce::MemoryOutputStream out;
    std::vector<juce::int64> offsets;
    auto beginObj = [&] { offsets.push_back ((juce::int64) out.getPosition()); out << juce::String ((int) offsets.size()) << " 0 obj\n"; };
    auto latin1 = [] (const juce::String& t)
    {
        juce::String s;
        for (auto c : t) s << ((c == '(' || c == ')' || c == '\\') ? "\\" + juce::String::charToString (c) : (c >= 32 && c < 256 ? juce::String::charToString (c) : juce::String ("?")));
        return s;
    };

    out << "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
    const int numFonts = 8;
    const int firstPageObj = 3 + numFonts + 1;   // 1 catalog, 2 pages, 3..10 fonts, 11 info
    // 1: catalog
    beginObj(); out << "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
    // 2: pages
    beginObj();
    out << "<< /Type /Pages /Count " << (int) pages.size() << " /Kids [";
    for (int i = 0; i < (int) pages.size(); ++i) out << (firstPageObj + i * 2) << " 0 R ";
    out << "] >>\nendobj\n";
    // 3..10: the built-in fonts
    const char* names[numFonts] = { "Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique",
                                    "Times-Roman", "Times-Bold", "Times-Italic", "Times-BoldItalic" };
    for (auto* nm : names) { beginObj(); out << "<< /Type /Font /Subtype /Type1 /BaseFont /" << nm << " /Encoding /WinAnsiEncoding >>\nendobj\n"; }
    // 11: info
    beginObj(); out << "<< /Title (" << latin1 (title) << ") /Producer (RENASOUND) /Creator (RENASOUND) >>\nendobj\n";
    for (auto& pg : pages)
    {
        const auto data = pg->content.toStdString();
        beginObj();
        out << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << juce::String (w, 2) << " " << juce::String (h, 2) << "] /Resources << /Font << ";
        for (int i = 0; i < numFonts; ++i) out << "/F" << (i + 1) << " " << (3 + i) << " 0 R ";
        out << ">> >> /Contents " << ((int) offsets.size() + 1) << " 0 R >>\nendobj\n";
        beginObj();
        out << "<< /Length " << (int) data.size() << " >>\nstream\n";
        out.write (data.data(), data.size());
        out << "\nendstream\nendobj\n";
    }
    const auto xref = out.getPosition();
    out << "xref\n0 " << ((int) offsets.size() + 1) << "\n0000000000 65535 f \n";
    for (auto o : offsets) out << juce::String (o).paddedLeft ('0', 10) << " 00000 n \n";
    out << "trailer\n<< /Size " << ((int) offsets.size() + 1) << " /Root 1 0 R /Info " << (3 + numFonts) << " 0 R >>\nstartxref\n" << (juce::int64) xref << "\n%%EOF\n";
    return file.replaceWithData (out.getData(), out.getDataSize());
}

// =============================================================================
//  Parts
// =============================================================================
Part partForTrack (const Project& p, const Track& t)
{
    Part part;
    part.name = t.name;
    std::vector<soundmatch::NoteInfo> forDrums;
    for (auto& c : t.clips)
    {
        if (c->type != Clip::Type::Midi) continue;
        for (auto n : c->notes)
        {
            if (n.start < 0 || n.start >= c->lengthBeats) continue;
            n.length = juce::jmin (n.length, c->lengthBeats - n.start);
            n.start += c->startBeat;
            part.notes.push_back (n);
            forDrums.push_back ({ n.pitch, n.start, n.length, n.velocity });
        }
    }
    std::sort (part.notes.begin(), part.notes.end(), [] (auto& a, auto& b) { return a.start < b.start || (a.start == b.start && a.pitch < b.pitch); });
    const auto type = t.instrument != nullptr ? t.instrument->type : juce::String();
    part.drums = type == "builtin:drums" || type == "builtin:drummachine" || soundmatch::notesLookLikeDrums (forDrums);
    juce::ignoreUnused (p);
    return part;
}

juce::String transposeName (int semitones)
{
    switch (semitones)
    {
        case 0:  return "Concert pitch";
        case 2:  return "Bb instrument (trumpet, clarinet, tenor sax)";
        case 9:  return "Eb instrument (alto sax)";
        case 14: return "Bb tenor sax / bass clarinet";
        case 21: return "Eb baritone sax";
        case 7:  return "F instrument (horn)";
        case 12: return "Octave up (guitar, bass)";
        default: return (semitones > 0 ? "+" : "") + juce::String (semitones) + " semitones";
    }
}

// =============================================================================
//  Engraving
// =============================================================================
Engraver::Engraver (const Part& p, const Options& o, int beatsPerBar, double tempo, double songEndBeat)
    : part (p), opt (o), bpb (juce::jlimit (1, 16, beatsPerBar)), bpm (tempo)
{
    double end = songEndBeat;
    for (auto& n : part.notes) end = std::max (end, n.start + n.length);
    numBars_ = juce::jmax (1, (int) std::ceil (end / bpb - 1.0e-6));
    build();
}

void Engraver::spell (int pitch, int& step, int& alter) const
{
    const int pc = ((pitch % 12) + 12) % 12;
    int bestLetter = 0, bestAlter = 99;
    // in the key?
    for (int l = 0; l < 7; ++l)
        if (((naturalPc[l] + keyAlter[l]) % 12 + 12) % 12 == pc) { bestLetter = l; bestAlter = keyAlter[l]; break; }
    if (bestAlter == 99)
    {
        // outside the key: a natural if there is one, else a sharp in sharp keys / a flat in flat keys
        for (int l = 0; l < 7; ++l)
            if (naturalPc[l] == pc) { bestLetter = l; bestAlter = 0; }
        if (bestAlter == 99)
        {
            const bool flats = keyFifths_ < 0;
            for (int l = 0; l < 7; ++l)
                if ((naturalPc[l] + (flats ? -1 : 1) + 12) % 12 == pc) { bestLetter = l; bestAlter = flats ? -1 : 1; }
        }
    }
    alter = bestAlter;
    const int natural = pitch - alter;
    const int octave = (int) std::floor (natural / 12.0) - 1;
    step = octave * 7 + bestLetter;
}

int Engraver::staffClef (int s) const
{
    if (clef_ == 3) return s == 0 ? 1 : 2;
    return clef_;
}

int Engraver::bottomStep (int s) const
{
    const int c = staffClef (s);
    return c == 2 ? 18 : 30;   // G2 in the bass clef, E4 in treble / drums
}

void Engraver::build()
{
    // ---- written pitches ----
    std::vector<MidiNote> written = part.notes;
    if (! part.drums)
        for (auto& n : written) n.pitch = juce::jlimit (0, 127, n.pitch + opt.transpose + (opt.clef == 4 ? 12 : 0));

    // ---- clef ----
    if (part.drums || opt.clef == 5) clef_ = 5;
    else if (opt.clef >= 1 && opt.clef <= 3) clef_ = opt.clef;
    else if (opt.clef == 4) clef_ = 1;   // guitar: written an octave up, treble clef (marked "8" below)
    else
    {
        if (written.empty()) clef_ = 1;
        else
        {
            std::vector<int> ps;
            int lo = 127, hi = 0;
            for (auto& n : written) { ps.push_back (n.pitch); lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); }
            std::nth_element (ps.begin(), ps.begin() + (long) ps.size() / 2, ps.end());
            const int median = ps[ps.size() / 2];
            int below = 0, above = 0;
            for (int p : ps) { if (p < 57) ++below; if (p > 64) ++above; }
            if (below > (int) ps.size() / 8 && above > (int) ps.size() / 8 && hi - lo > 19) clef_ = 3;
            else clef_ = median >= 57 ? 1 : 2;
        }
    }
    staffCount = clef_ == 3 ? 2 : 1;

    // ---- key ----
    if (clef_ == 5) keyFifths_ = 0;
    else if (opt.key != 99) keyFifths_ = juce::jlimit (-7, 7, opt.key);
    else
    {
        std::array<double, 12> chroma {};
        for (auto& n : written) chroma[(size_t) (n.pitch % 12)] += std::min (n.length, 4.0);
        double best = -2; int bestKey = 0; bool bestMinor = false;
        double total = 0;
        for (auto v : chroma) total += v;
        if (total > 0)
            for (int k = 0; k < 12; ++k)
                for (int m = 0; m < 2; ++m)
                {
                    const double* prof = m ? minorProfile : majorProfile;
                    double mx = total / 12, my = 0, sxy = 0, sxx = 0, syy = 0;
                    for (int i = 0; i < 12; ++i) my += prof[i];
                    my /= 12;
                    for (int i = 0; i < 12; ++i)
                    {
                        const double x = chroma[(size_t) ((i + k) % 12)] - mx, y = prof[i] - my;
                        sxy += x * y; sxx += x * x; syy += y * y;
                    }
                    const double c = sxx > 0 ? sxy / std::sqrt (sxx * syy) : 0;
                    if (c > best) { best = c; bestKey = k; bestMinor = m == 1; }
                }
        keyFifths_ = total > 0 && best > 0.3 ? fifthsForMajorTonic (bestMinor ? (bestKey + 3) % 12 : bestKey) : 0;
    }
    std::fill (std::begin (keyAlter), std::end (keyAlter), 0);
    static const int sharpOrder[7] = { 3, 0, 4, 1, 5, 2, 6 }, flatOrder[7] = { 6, 2, 5, 1, 4, 0, 3 };
    for (int i = 0; i < std::abs (keyFifths_); ++i) keyAlter[keyFifths_ > 0 ? sharpOrder[i] : flatOrder[i]] = keyFifths_ > 0 ? 1 : -1;

    // ---- per staff: chords and rests on the 32nd grid ----
    const int q = juce::jlimit (1, 8, opt.grid);
    const int bt = barTicks();
    const int totalTicks = numBars_ * bt;
    std::vector<Bar> built ((size_t) numBars_);
    for (int b = 0; b < numBars_; ++b) built[(size_t) b].index = b;

    for (int s = 0; s < staffCount; ++s)
    {
        struct Chord { std::set<int> pitches; int end = 0; };
        std::map<int, Chord> chords;
        for (auto& n : written)
        {
            if (staffCount == 2 && ((s == 0) != (n.pitch >= 60))) continue;
            const int st = (int) std::lround (n.start * 8.0 / q) * q;
            int en = (int) std::lround ((n.start + n.length) * 8.0 / q) * q;
            if (en <= st) en = st + q;
            if (st >= totalTicks || st < 0) continue;
            auto& c = chords[st];
            c.pitches.insert (n.pitch);
            c.end = clef_ == 5 ? totalTicks : std::max (c.end, std::min (en, totalTicks));   // drum hits ring until the next one
        }
        // a timeline of (start, end, pitches): each chord lasts until it ends or the next one starts
        struct Seg { int start, end; std::vector<int> pitches; };
        std::vector<Seg> segs;
        int cursor = 0;
        for (auto it = chords.begin(); it != chords.end(); ++it)
        {
            const int st = it->first;
            auto next = std::next (it);
            const int nextStart = next != chords.end() ? next->first : totalTicks;
            int en = std::min (it->second.end, nextStart);
            // a long note let go a sixteenth early is played legato, not "note + tiny rest": hold it to the next note / bar line
            const int barEnd = (st / barTicks() + 1) * barTicks();
            const int target = std::min (nextStart, barEnd);
            if (en - st >= 8 && target > en && target - en <= 2) en = target;
            if (st > cursor) segs.push_back ({ cursor, st, {} });
            segs.push_back ({ st, en, std::vector<int> (it->second.pitches.begin(), it->second.pitches.end()) });
            cursor = en;
        }
        if (cursor < totalTicks) segs.push_back ({ cursor, totalTicks, {} });

        // cut into bars, then into values a musician reads (ties between the pieces)
        for (auto& sg : segs)
        {
            struct Piece { int bar, tick, len; };
            std::vector<Piece> pieces;
            for (int t = sg.start; t < sg.end;)
            {
                const int bar = t / bt, inBar = t % bt;
                int remaining = std::min (sg.end - t, bt - inBar);
                int p = inBar;
                while (remaining > 0)
                {
                    static const int values[] = { 32, 24, 16, 12, 8, 6, 4, 3, 2, 1 };
                    int v = 1;
                    for (int cand : values)
                    {
                        if (cand > remaining || p + cand > bt) continue;
                        bool ok;
                        if (cand == 32)      ok = p == 0;
                        else if (cand == 24) ok = p == 0 && ! sg.pitches.empty();
                        else if (cand == 16) ok = p % 16 == 0;
                        else if (cand == 12) ok = p % 16 == 0 && ! sg.pitches.empty();
                        else if (cand == 8)  ok = p % 8 == 0;
                        else if (cand == 6)  ok = p % 8 == 0 && (p % 8) + 6 <= 8 && ! sg.pitches.empty();
                        else if (cand == 4)  ok = p % 4 == 0;
                        else if (cand == 3)  ok = p % 4 == 0 && ! sg.pitches.empty();
                        else if (cand == 2)  ok = p % 2 == 0;
                        else                 ok = true;
                        if (cand < 8 && (p % 8) + cand > 8) ok = false;   // short values don't cross the beat
                        if (ok) { v = cand; break; }
                    }
                    pieces.push_back ({ bar, p, v });
                    p += v; remaining -= v;
                }
                t = bar * bt + p;
            }
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                Event e;
                e.tick = pieces[i].tick;
                e.dur = pieces[i].len;
                e.dotted = e.dur == 24 || e.dur == 12 || e.dur == 6 || e.dur == 3;
                e.base = e.dotted ? e.dur * 2 / 3 : e.dur;
                e.rest = sg.pitches.empty();
                for (int pitch : sg.pitches)
                {
                    Head h;
                    h.pitch = pitch;
                    if (clef_ == 5) h.step = drumStep (pitch, h.cross);
                    else spell (pitch, h.step, h.alter);
                    h.tiedFromPrev = i > 0;
                    h.tieToNext = i + 1 < pieces.size();
                    if (clef_ == 5) { h.tiedFromPrev = false; h.tieToNext = false; }   // drum hits aren't held
                    // two drums on one line (open + closed hat): keep one head
                    bool dup = false;
                    for (auto& o : e.heads) if (o.step == h.step) dup = true;
                    if (! dup) e.heads.push_back (h);
                }
                std::sort (e.heads.begin(), e.heads.end(), [] (auto& a, auto& b) { return a.step < b.step; });
                auto& bar = built[(size_t) pieces[i].bar];
                if (! e.rest) bar.empty = false;
                bar.staff[s].push_back (e);
                if (clef_ == 5 && ! e.rest) break;   // drums: just the hit, the rest of its length is silence
            }
        }
    }

    // drum hits: silence between them is written as rests
    if (clef_ == 5)
        for (auto& bar : built)
        {
            auto& ev = bar.staff[0];
            std::vector<Event> hits;
            for (auto& e : ev) if (! e.rest) hits.push_back (e);
            std::sort (hits.begin(), hits.end(), [] (auto& a, auto& b) { return a.tick < b.tick; });
            std::vector<Event> fixed;
            auto restsBetween = [&] (int from, int to)
            {
                for (int p = from; p < to;)
                {
                    static const int values[] = { 32, 16, 8, 4, 2, 1 };
                    int v = 1;
                    for (int cand : values)
                        if (p + cand <= to && p % cand == 0 && (cand >= 8 || (p % 8) + cand <= 8)) { v = cand; break; }
                    Event r; r.tick = p; r.dur = v; r.base = v; r.rest = true;
                    fixed.push_back (r);
                    p += v;
                }
            };
            int cursor = 0;
            for (size_t i = 0; i < hits.size(); ++i)
            {
                auto h = hits[i];
                if (h.tick < cursor) continue;
                restsBetween (cursor, h.tick);
                const int next = i + 1 < hits.size() ? hits[i + 1].tick : bt;
                if (h.tick + h.dur > next)
                {
                    // the hit is as long as the gap to the next one allows, in a value that fits the beat
                    static const int values[] = { 32, 16, 8, 4, 2, 1 };
                    for (int cand : values)
                        if (h.tick + cand <= next && h.tick % cand == 0 && (cand >= 8 || (h.tick % 8) + cand <= 8)) { h.dur = h.base = cand; h.dotted = false; break; }
                }
                fixed.push_back (h);
                cursor = h.tick + h.dur;
            }
            if (! hits.empty()) restsBetween (cursor, bt);
            ev = fixed;
        }

    // ---- accidentals, once per bar ----
    for (auto& bar : built)
        for (int s = 0; s < staffCount; ++s)
        {
            std::map<int, int> state;   // step -> alteration in force
            std::sort (bar.staff[s].begin(), bar.staff[s].end(), [] (auto& a, auto& b) { return a.tick < b.tick; });
            for (auto& e : bar.staff[s])
                for (auto& h : e.heads)
                {
                    if (clef_ == 5) continue;
                    const int letter = ((h.step % 7) + 7) % 7;
                    const int current = state.count (h.step) ? state[h.step] : keyAlter[letter];
                    if (h.tiedFromPrev) continue;
                    if (h.alter != current) { h.showAccidental = true; state[h.step] = h.alter; }
                }
            // a staff with nothing in this bar: one bar rest
            bool any = false;
            for (auto& e : bar.staff[s]) if (! e.rest) any = true;
            if (! any)
            {
                bar.staff[s].clear();
                Event r; r.tick = 0; r.dur = bt; r.base = 32; r.rest = true; r.barRest = true;
                bar.staff[s].push_back (r);
            }
        }

    // ---- merge runs of empty bars into multi-bar rests ----
    bars.clear();
    for (size_t i = 0; i < built.size();)
    {
        if (opt.multiRests && built[i].empty)
        {
            size_t j = i;
            while (j < built.size() && built[j].empty) ++j;
            if (j - i >= 2)
            {
                Bar m = built[i];
                m.multiRest = (int) (j - i);
                bars.push_back (m);
                i = j;
                continue;
            }
        }
        bars.push_back (built[i]);
        ++i;
    }
}

juce::String Engraver::partLabel() const
{
    juce::String s = part.name;
    if (opt.transpose != 0 && ! part.drums) s << " (" << transposeName (opt.transpose).upToFirstOccurrenceOf (" (", false, false) << ")";
    return s;
}

float Engraver::staffGap() const { return 7.0f * spec.staffSpace; }

float Engraver::systemHeight() const
{
    return 4.0f * spec.staffSpace + (staffCount == 2 ? staffGap() + 4.0f * spec.staffSpace : 0.0f);
}

float Engraver::headerWidthFor (bool first) const
{
    const float sp = spec.staffSpace;
    float w = (staffCount == 2 ? 1.6f : 0.0f) * sp + 4.6f * sp;          // brace + clef
    w += std::abs (keyFifths_) * 1.0f * sp + (keyFifths_ != 0 ? 0.6f * sp : 0.0f);
    if (first) w += 2.6f * sp;                                             // time signature
    return w + 0.8f * sp;
}

float Engraver::barMinWidth (const Bar& bar, std::vector<std::pair<int, float>>& slotWidths) const
{
    const float sp = spec.staffSpace;
    slotWidths.clear();
    if (bar.multiRest > 1) { slotWidths.push_back ({ 0, 10.0f * sp }); return 12.0f * sp; }
    bool allBarRests = true;
    for (int s = 0; s < staffCount; ++s) for (auto& e : bar.staff[s]) if (! e.barRest) allBarRests = false;
    if (allBarRests) { slotWidths.push_back ({ 0, 6.0f * sp }); return 7.0f * sp; }

    std::map<int, std::pair<int, float>> slots;   // tick -> (shortest value, extra room)
    for (int s = 0; s < staffCount; ++s)
        for (auto& e : bar.staff[s])
        {
            if (e.barRest) continue;
            auto& sl = slots[e.tick];
            if (sl.first == 0 || e.dur < sl.first) sl.first = e.dur;
            float extra = 0;
            int nAcc = 0;
            for (auto& h : e.heads) if (h.showAccidental) ++nAcc;
            if (nAcc > 0) extra += 1.3f + (nAcc > 1 ? 1.0f : 0.0f);
            if (e.dotted) extra += 0.6f;
            for (size_t k = 1; k < e.heads.size(); ++k) if (e.heads[k].step - e.heads[k - 1].step == 1) { extra += 1.0f; break; }
            sl.second = std::max (sl.second, extra);
        }
    float total = 1.2f * sp;
    for (auto& [tick, sl] : slots)
    {
        const float w = sp * (1.6f + 2.4f * std::sqrt (sl.first / 8.0f) + sl.second);
        slotWidths.push_back ({ tick, w });
        total += w;
    }
    return total + 0.6f * sp;
}

void Engraver::layout (const PageSpec& ps)
{
    spec = ps;
    systems.clear();
    pageSystems.clear();
    const float sp = spec.staffSpace;
    const float contentW = spec.width - 2 * spec.margin;

    // ---- systems ----
    std::vector<std::vector<std::pair<int, float>>> slotW (bars.size());
    std::vector<float> minW (bars.size());
    for (size_t i = 0; i < bars.size(); ++i) minW[i] = barMinWidth (bars[i], slotW[i]);

    size_t i = 0;
    bool first = true;
    while (i < bars.size())
    {
        System sys;
        sys.first = first;
        sys.headerWidth = headerWidthFor (first);
        const float avail = contentW - sys.headerWidth;
        float used = 0;
        size_t j = i;
        while (j < bars.size() && (j == i || used + minW[j] <= avail)) used += minW[j++];
        const bool last = j >= bars.size();
        const float scale = (last && used < avail * 0.65f) ? std::min (1.6f, avail / std::max (1.0f, used)) : avail / std::max (1.0f, used);
        float x = spec.margin + sys.headerWidth;
        for (size_t k = i; k < j; ++k)
        {
            PlacedBar pb;
            pb.bar = (int) k;
            pb.x = x;
            pb.width = minW[k] * scale;
            float sx = x + 1.2f * sp * scale;
            for (auto& [tick, w] : slotW[k])
            {
                // the head goes after the room kept for accidentals
                float acc = 0;
                for (int s = 0; s < staffCount; ++s)
                    for (auto& e : bars[k].staff[s])
                        if (e.tick == tick && ! e.barRest)
                            for (auto& h : e.heads) if (h.showAccidental) acc = 1.3f * sp;
                pb.slots.push_back ({ tick, sx + acc });
                sx += w * scale;
            }
            x += pb.width;
            sys.bars.push_back (pb);
        }
        systems.push_back (sys);
        i = j;
        first = false;
    }

    // ---- pages ----
    const float sysH = systemHeight();
    const float gapBetween = 8.5f * sp;
    const float headerH = spec.title.isNotEmpty() ? 16.0f * sp : 4.0f * sp;
    const float footerH = spec.footer ? 4.0f * sp : 0.0f;
    float y = spec.margin + headerH + 5.0f * sp;
    pageSystems.push_back ({});
    for (size_t s = 0; s < systems.size(); ++s)
    {
        if (spec.height > 0 && ! pageSystems.back().empty() && y + sysH + 3.0f * sp > spec.height - spec.margin - footerH)
        {
            pageSystems.push_back ({});
            y = spec.margin + 4.0f * sp;
        }
        systems[s].y = y;
        pageSystems.back().push_back ((int) s);
        y += sysH + gapBetween;
    }
    endlessHeight = y + spec.margin;
}

float Engraver::pageHeight (int) const { return spec.height > 0 ? spec.height : endlessHeight; }

void Engraver::drawPage (Canvas& c, int page, juce::Colour ink) const
{
    if (page < 0 || page >= (int) pageSystems.size()) return;
    const float sp = spec.staffSpace;
    c.setColour (ink);

    if (page == 0)
    {
        float y = spec.margin + 3.2f * sp;
        if (spec.title.isNotEmpty())
        {
            c.text (spec.title, spec.width / 2, y + 2.6f * sp, 3.6f * sp, true, false, true, 0);
            y += 4.6f * sp;
            if (spec.subtitle.isNotEmpty()) c.text (spec.subtitle, spec.width / 2, y + 1.4f * sp, 1.9f * sp, false, true, true, 0);
            y += 4.0f * sp;
        }
        // the part's name on the left, the tempo above the first bar
        c.text (partLabel(), spec.margin, y + 1.0f * sp, 1.9f * sp, true, false, true, -1);
        const float tx = spec.margin + ((float) partLabel().length() * 1.05f + 3.0f) * sp;
        const float ty = y + 0.75f * sp;
        c.fillPath (noteHead (tx, ty, sp * 0.8f, 8, false));
        c.line (tx + headW * sp * 0.8f - 0.08f * sp, ty, tx + headW * sp * 0.8f - 0.08f * sp, ty - 2.6f * sp, 0.12f * sp);
        c.text ("= " + juce::String (juce::roundToInt (bpm)), tx + 1.5f * sp, ty + 0.45f * sp, 1.7f * sp, true, false, true, -1);
        if (spec.height > 0) c.text (juce::String (bpb) + "/4 time", spec.width - spec.margin, y + 1.0f * sp, 1.5f * sp, false, true, true, 1);
    }

    for (int s : pageSystems[(size_t) page]) drawSystem (c, systems[(size_t) s], 0, ink);

    if (spec.footer && spec.height > 0)
    {
        const float fy = spec.height - spec.margin * 0.6f;
        if (page > 0) c.text (partLabel() + "  -  " + spec.title, spec.margin, fy, 1.4f * sp, false, true, true, -1);
        c.text (juce::String (page + 1) + " / " + juce::String (numPages()), spec.width - spec.margin, fy, 1.4f * sp, false, false, true, 1);
    }
}

void Engraver::drawSystem (Canvas& c, const System& sys, float, juce::Colour ink) const
{
    const float sp = spec.staffSpace;
    const float x0 = spec.margin + (staffCount == 2 ? 1.6f * sp : 0.0f);
    const float x1 = sys.bars.empty() ? spec.width - spec.margin : sys.bars.back().x + sys.bars.back().width;
    const float lineW = 0.11f * sp;

    float staffTop[2] = { sys.y, sys.y + 4.0f * sp + staffGap() };
    for (int s = 0; s < staffCount; ++s)
        for (int l = 0; l < 5; ++l)
            c.line (x0, staffTop[s] + l * sp, x1, staffTop[s] + l * sp, lineW);

    const float bottomY = staffTop[staffCount - 1] + 4.0f * sp;
    c.line (x0, sys.y, x0, bottomY, 0.16f * sp);
    if (staffCount == 2)
    {
        // a brace
        const float bx = x0 - 0.5f * sp, top = sys.y, bot = bottomY, mid = (top + bot) / 2;
        juce::Path br;
        br.startNewSubPath (bx, top);
        br.cubicTo (bx - 1.4f * sp, top + (mid - top) * 0.3f, bx + 0.4f * sp, mid - (mid - top) * 0.25f, bx - 1.1f * sp, mid);
        br.cubicTo (bx + 0.4f * sp, mid + (bot - mid) * 0.25f, bx - 1.4f * sp, bot - (bot - mid) * 0.3f, bx, bot);
        br.cubicTo (bx - 1.0f * sp, bot - (bot - mid) * 0.3f, bx + 0.7f * sp, mid + (bot - mid) * 0.25f, bx - 0.8f * sp, mid);
        br.cubicTo (bx + 0.7f * sp, mid - (mid - top) * 0.25f, bx - 1.0f * sp, top + (mid - top) * 0.3f, bx, top);
        br.closeSubPath();
        c.fillPath (br);
    }

    // clef, key, time
    for (int s = 0; s < staffCount; ++s)
    {
        const int cl = staffClef (s);
        const float top = staffTop[s];
        float x = x0 + 0.5f * sp;
        if (cl == 2) c.fillPath (bassClef (x, top + 1.0f * sp, sp));
        else if (cl == 5) c.fillPath (percClef (x, top + 2.0f * sp, sp));
        else
        {
            c.fillPath (trebleClef (x, top + 3.0f * sp, sp));
            if (opt.clef == 4) c.text ("8", x + 1.0f * sp, top + 7.6f * sp, 1.3f * sp, false, true, true, 0);
        }
        x = x0 + 4.6f * sp;
        if (keyFifths_ != 0)
        {
            // where each sharp / flat sits, as steps above the bottom line (treble); the bass clef is two steps lower
            static const int sharpSteps[7] = { 8, 5, 9, 6, 3, 7, 4 };   // F C G D A E B
            static const int flatSteps[7]  = { 4, 7, 3, 6, 2, 5, 1 };   // B E A D G C F
            const int shift = cl == 2 ? -2 : 0;
            for (int k = 0; k < std::abs (keyFifths_); ++k)
            {
                const int st = (keyFifths_ > 0 ? sharpSteps[k] : flatSteps[k]) + shift;
                const float y = top + 4.0f * sp - st * sp / 2;
                c.fillPath (accidental (keyFifths_ > 0 ? 1 : -1, x, y, sp));
                x += 1.0f * sp;
            }
            x += 0.6f * sp;
        }
        if (sys.first)
        {
            c.text (juce::String (bpb), x + 0.9f * sp, top + 1.85f * sp, 2.9f * sp, true, false, true, 0);
            c.text ("4", x + 0.9f * sp, top + 3.85f * sp, 2.9f * sp, true, false, true, 0);
        }
    }
    if (! sys.first && ! sys.bars.empty())
        c.text (juce::String (bars[(size_t) sys.bars.front().bar].index + 1), x0, sys.y - 1.2f * sp, 1.3f * sp, false, true, true, -1);

    std::vector<std::pair<juce::Point<float>, int>> openTies[2];
    for (auto& pb : sys.bars)
    {
        const auto& bar = bars[(size_t) pb.bar];
        for (int s = 0; s < staffCount; ++s)
        {
            if (bar.multiRest > 1)
            {
                const float my = staffTop[s] + 2.0f * sp;
                c.fillRect ({ pb.x + 1.5f * sp, my - 0.45f * sp, pb.width - 3.0f * sp, 0.9f * sp });
                c.line (pb.x + 1.5f * sp, my - 1.0f * sp, pb.x + 1.5f * sp, my + 1.0f * sp, 0.15f * sp);
                c.line (pb.x + pb.width - 1.5f * sp, my - 1.0f * sp, pb.x + pb.width - 1.5f * sp, my + 1.0f * sp, 0.15f * sp);
                c.text (juce::String (bar.multiRest), pb.x + pb.width / 2, staffTop[s] - 0.8f * sp, 2.4f * sp, true, false, true, 0);
                continue;
            }
            drawStaffEvents (c, bar, s, pb, staffTop[s], sp, ink, openTies[s], x1);
        }
        // bar line (through both staves of a grand staff); a final double bar at the very end
        const float bx = pb.x + pb.width;
        if (pb.bar == (int) bars.size() - 1)
        {
            c.line (bx - 0.75f * sp, sys.y, bx - 0.75f * sp, bottomY, 0.16f * sp);
            c.fillRect ({ bx - 0.5f * sp, sys.y, 0.5f * sp, bottomY - sys.y });
        }
        else c.line (bx, sys.y, bx, bottomY, 0.16f * sp);
    }
    // ties still open at the end of the line run to the edge
    for (int s = 0; s < staffCount; ++s)
        for (auto& [pt, dir] : openTies[s])
            c.fillPath (tie (pt.x, x1 + 0.5f * sp, pt.y, dir > 0, sp));
}

void Engraver::drawStaffEvents (Canvas& c, const Bar& bar, int s, const PlacedBar& pb, float top, float sp, juce::Colour,
                                std::vector<std::pair<juce::Point<float>, int>>& openTies, float) const
{
    const int bottom = bottomStep (s);
    const bool drums = staffClef (s) == 5;
    const float middleY = top + 2.0f * sp;
    auto yOf = [&] (int step) { return top + 4.0f * sp - (step - bottom) * sp / 2; };
    auto xOf = [&] (int tick)
    {
        for (auto& sl : pb.slots) if (sl.tick == tick) return sl.x;
        return pb.x + 1.0f * sp;
    };

    const auto& events = bar.staff[s];
    // ---- stems and beams ----
    for (auto& e : events)
    {
        e.x = xOf (e.tick);
        e.beamed = false;
        if (e.rest || e.heads.empty()) continue;
        double mean = 0;
        for (auto& h : e.heads) mean += h.step;
        mean /= (double) e.heads.size();
        e.stemUp = drums ? true : mean < bottom + 4;
        const float topHead = yOf (e.heads.back().step), botHead = yOf (e.heads.front().step);
        e.stemEndY = e.stemUp ? std::min (topHead - 3.5f * sp, middleY) : std::max (botHead + 3.5f * sp, middleY);
    }
    // groups of eighths and shorter inside one beat
    std::vector<std::vector<const Event*>> groups;
    {
        std::vector<const Event*> cur;
        int curBeat = -1;
        for (auto& e : events)
        {
            const bool beamable = ! e.rest && e.base <= 4 && ! e.heads.empty();
            const int beat = e.tick / 8;
            if (! beamable || beat != curBeat)
            {
                if (cur.size() >= 2) groups.push_back (cur);
                cur.clear();
            }
            if (beamable) { cur.push_back (&e); curBeat = beat; }
            else curBeat = -1;
        }
        if (cur.size() >= 2) groups.push_back (cur);
    }
    for (auto& gp : groups)
    {
        double mean = 0; int n = 0;
        for (auto* e : gp) for (auto& h : e->heads) { mean += h.step; ++n; }
        const bool up = drums ? true : mean / n < bottom + 4;
        auto stemX = [&] (const Event* e) { return up ? e->x + headW * sp - 0.06f * sp : e->x + 0.06f * sp; };
        auto naturalEnd = [&] (const Event* e) { return up ? yOf (e->heads.back().step) - 3.5f * sp : yOf (e->heads.front().step) + 3.5f * sp; };
        float y1 = naturalEnd (gp.front()), y2 = naturalEnd (gp.back());
        const float maxSlope = 1.0f * sp;
        y2 = juce::jlimit (y1 - maxSlope, y1 + maxSlope, y2);
        const float xa = stemX (gp.front()), xb = stemX (gp.back());
        auto beamY = [&] (float x) { return xb > xa ? y1 + (y2 - y1) * (x - xa) / (xb - xa) : y1; };
        // every stem at least 2.8 spaces long
        float shift = 0;
        for (auto* e : gp)
        {
            const float head = up ? yOf (e->heads.back().step) : yOf (e->heads.front().step);
            const float by = beamY (stemX (e));
            if (up) shift = std::min (shift, (head - 2.8f * sp) - by);
            else    shift = std::max (shift, (head + 2.8f * sp) - by);
        }
        y1 += shift; y2 += shift;
        for (auto* e : gp) { e->stemUp = up; e->beamed = true; e->stemEndY = beamY (stemX (e)); }
        // the beams: one for eighths, a second where neighbours are sixteenths, a third for 32nds
        const float thick = 0.48f * sp, dir = up ? 1.0f : -1.0f;
        auto beam = [&] (float xs, float xe, int level)
        {
            const float off = dir * level * 0.75f * sp;
            juce::Path p;
            p.startNewSubPath (xs, beamY (xs) + off);
            p.lineTo (xe, beamY (xe) + off);
            p.lineTo (xe, beamY (xe) + off + dir * thick);
            p.lineTo (xs, beamY (xs) + off + dir * thick);
            p.closeSubPath();
            c.fillPath (p);
        };
        beam (xa - 0.06f * sp, xb + 0.06f * sp, 0);
        for (int level = 1; level <= 2; ++level)
        {
            const int need = level == 1 ? 2 : 1;   // value at most: 16th for level 1, 32nd for level 2
            for (size_t k = 0; k < gp.size(); ++k)
            {
                if (gp[k]->base > need) continue;
                const bool prev = k > 0 && gp[k - 1]->base <= need;
                const bool next = k + 1 < gp.size() && gp[k + 1]->base <= need;
                if (next) beam (stemX (gp[k]), stemX (gp[k + 1]), level);
                else if (! prev)
                {
                    // a lone short note: a stub towards its neighbour
                    const float sx = stemX (gp[k]);
                    if (k + 1 < gp.size()) beam (sx, sx + 1.1f * sp, level);
                    else beam (sx - 1.1f * sp, sx, level);
                }
            }
        }
    }

    // ---- notes and rests ----
    for (size_t ei = 0; ei < events.size(); ++ei)
    {
        const auto& e = events[ei];
        if (e.barRest)
        {
            c.fillPath (restGlyph (32, pb.x + pb.width / 2 - 0.6f * sp, middleY, sp));
            continue;
        }
        if (e.rest)
        {
            c.fillPath (restGlyph (e.base, e.x, middleY, sp));
            if (e.dotted) c.fillPath ([&] { juce::Path d; d.addEllipse (e.x + 1.6f * sp, middleY - 0.75f * sp, 0.36f * sp, 0.36f * sp); return d; }());
            continue;
        }

        // heads, flipping a head to the other side of the stem where two are a step apart
        std::vector<float> headX (e.heads.size(), e.x);
        if (e.stemUp)
        {
            for (size_t k = 1; k < e.heads.size(); ++k)
                if (e.heads[k].step - e.heads[k - 1].step == 1 && headX[k - 1] == e.x) headX[k] = e.x + headW * sp - 0.08f * sp;
        }
        else
        {
            for (size_t k = e.heads.size() - 1; k-- > 0;)
                if (e.heads[k + 1].step - e.heads[k].step == 1 && headX[k + 1] == e.x) headX[k] = e.x - headW * sp + 0.08f * sp;
        }
        int accColumn = 0, lastAccStep = -100;
        for (size_t k = e.heads.size(); k-- > 0;)
        {
            const auto& h = e.heads[k];
            const float y = yOf (h.step);
            c.fillPath (noteHead (headX[k], y, sp, e.base, h.cross));
            // ledger lines
            for (int st = bottom - 2; st >= h.step; st -= 2)
                c.line (headX[k] - 0.35f * sp, yOf (st), headX[k] + (headW + 0.35f) * sp, yOf (st), 0.14f * sp);
            for (int st = bottom + 10; st <= h.step; st += 2)
                c.line (headX[k] - 0.35f * sp, yOf (st), headX[k] + (headW + 0.35f) * sp, yOf (st), 0.14f * sp);
            if (h.showAccidental)
            {
                accColumn = (lastAccStep - h.step < 6) ? accColumn + 1 : 0;
                lastAccStep = h.step;
                const float ax = std::min (e.x, headX[k]) - (accidentalWidth (h.alter) + 0.25f) * sp - accColumn * 1.05f * sp;
                c.fillPath (accidental (h.alter, ax, y, sp));
            }
            if (e.dotted)
            {
                const bool onLine = ((h.step - bottom) % 2 + 2) % 2 == 0;
                const float dy = onLine ? -0.5f * sp : 0.0f;
                juce::Path d; d.addEllipse (e.x + (headW + (e.base >= 32 ? 0.6f : 0.35f)) * sp, y + dy - 0.18f * sp, 0.36f * sp, 0.36f * sp);
                c.fillPath (d);
            }
            // ties: finish one coming in, start one going out
            if (h.tiedFromPrev)
            {
                bool found = false;
                for (auto it = openTies.begin(); it != openTies.end(); ++it)
                    if (std::abs (it->first.y - (y + (it->second > 0 ? 0.55f : -0.55f) * sp)) < 0.1f * sp)
                    {
                        c.fillPath (tie (it->first.x, headX[k] + 0.1f * sp, it->first.y, it->second > 0, sp));
                        openTies.erase (it);
                        found = true;
                        break;
                    }
                if (! found && headX[k] - 3.0f * sp > pb.x - 30.0f * sp)
                    c.fillPath (tie (std::max (pb.x - 2.0f * sp, headX[k] - 3.0f * sp), headX[k] + 0.1f * sp, y + (e.stemUp ? 0.55f : -0.55f) * sp, e.stemUp, sp));
            }
            if (h.tieToNext)
                openTies.push_back ({ { headX[k] + (headW - 0.05f) * sp, y + (e.stemUp ? 0.55f : -0.55f) * sp }, e.stemUp ? 1 : -1 });
        }

        // the stem, and flags when it isn't beamed
        if (e.base < 32)
        {
            const float sx = e.stemUp ? e.x + headW * sp - 0.06f * sp : e.x + 0.06f * sp;
            const float from = e.stemUp ? yOf (e.heads.front().step) : yOf (e.heads.back().step);
            c.line (sx, from, sx, e.stemEndY, 0.12f * sp);
            if (! e.beamed && e.base <= 4)
            {
                const int flags = e.base >= 4 ? 1 : e.base >= 2 ? 2 : 3;
                auto f = flagGlyph (sx, e.stemEndY, e.stemUp, flags, sp);
                if (! e.stemUp) f.applyTransform (juce::AffineTransform::scale (1.0f, 1.0f));
                c.fillPath (f);
            }
        }
    }
}

bool Engraver::beatToPoint (double beat, juce::Point<float>& topLeft, float& height) const
{
    const int bt = barTicks();
    const double tick = beat * 8.0;
    for (auto& sys : systems)
        for (auto& pb : sys.bars)
        {
            const auto& bar = bars[(size_t) pb.bar];
            const int span = bar.multiRest > 1 ? bar.multiRest : 1;
            const double t0 = (double) bar.index * bt, t1 = t0 + span * bt;
            if (tick < t0 || tick >= t1) continue;
            float x;
            if (bar.multiRest > 1 || pb.slots.size() < 2)
                x = pb.x + (float) ((tick - t0) / (t1 - t0)) * pb.width;
            else
            {
                // between the notes around it
                const double inBar = tick - t0;
                x = pb.x + pb.width;
                float prevX = pb.x; double prevT = 0;
                for (auto& sl : pb.slots)
                {
                    if (sl.tick > inBar) { x = prevX + (float) ((inBar - prevT) / std::max (1.0e-9, sl.tick - prevT)) * (sl.x - prevX); break; }
                    prevX = sl.x; prevT = sl.tick;
                }
                if (inBar >= pb.slots.back().tick)
                    x = pb.slots.back().x + (float) ((inBar - pb.slots.back().tick) / std::max (1.0, (double) bt - pb.slots.back().tick)) * (pb.x + pb.width - pb.slots.back().x);
            }
            topLeft = { x, sys.y - 2.0f * spec.staffSpace };
            height = systemHeight() + 4.0f * spec.staffSpace;
            return true;
        }
    return false;
}

double Engraver::pointToBeat (juce::Point<float> p) const
{
    const int bt = barTicks();
    for (auto& sys : systems)
    {
        if (p.y < sys.y - 4.0f * spec.staffSpace || p.y > sys.y + systemHeight() + 4.0f * spec.staffSpace) continue;
        for (auto& pb : sys.bars)
        {
            if (p.x < pb.x || p.x >= pb.x + pb.width) continue;
            const auto& bar = bars[(size_t) pb.bar];
            const int span = bar.multiRest > 1 ? bar.multiRest : 1;
            double tick = (double) bar.index * bt;
            if (bar.multiRest > 1 || pb.slots.empty()) tick += (p.x - pb.x) / pb.width * span * bt;
            else
            {
                // the note at or before the click
                for (auto& sl : pb.slots) if (sl.x - 0.5f * spec.staffSpace <= p.x) tick = (double) bar.index * bt + sl.tick;
            }
            return tick / 8.0;
        }
    }
    return -1;
}

} // namespace rs::score
