// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/FxArt.h"

#include "EncoreFxArt.h"
#include "ui/theme/EncoreFxTheme.h"

#include <map>

namespace encore::kit::fxArt
{

namespace
{
    /** The packed art (one zip in the binary data, see CMakeLists.txt), its
        entries by path under Resources/ui/fx, and the decoded images; let go
        at JUCE's shutdown, as the amp art is. */
    struct Cache final : private juce::DeletedAtShutdown
    {
        Cache()
            : stream (EncoreFxArt::fxart_zip, (size_t) EncoreFxArt::fxart_zipSize, false),
              zip (stream)
        {
            for (int i = 0; i < zip.getNumEntries(); ++i)
                if (const auto* entry = zip.getEntry (i))
                    entries[entry->filename.fromFirstOccurrenceOf ("fx/", false, false)] = i;
        }

        ~Cache() override { clearSingletonInstance(); }

        juce::MemoryInputStream stream;   // over the binary data, no copy
        juce::ZipFile zip;
        std::map<juce::String, int> entries;
        std::map<juce::String, juce::Image> images;

        JUCE_DECLARE_SINGLETON_INLINE (Cache, false)
    };

    std::map<juce::String, juce::Image>& cache()
    {
        return Cache::getInstance()->images;
    }

    /** CSS brightness(b) saturate(s) (Filter Effects spec) on unpremultiplied colour. */
    juce::Image dimmed (const juce::Image& source, float brightness, float saturation)
    {
        auto image = source.createCopy();
        const float k = saturation;
        const float m[3][3] {
            { 0.213f + 0.787f * k, 0.715f - 0.715f * k, 0.072f - 0.072f * k },
            { 0.213f - 0.213f * k, 0.715f + 0.285f * k, 0.072f - 0.072f * k },
            { 0.213f - 0.213f * k, 0.715f - 0.715f * k, 0.072f + 0.928f * k },
        };
        juce::Image::BitmapData bits (image, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < bits.height; ++y)
            for (int x = 0; x < bits.width; ++x)
            {
                const auto px = bits.getPixelColour (x, y);

                if (px.getAlpha() == 0)
                    continue;

                const float in[3] { px.getFloatRed() * brightness, px.getFloatGreen() * brightness, px.getFloatBlue() * brightness };
                float out[3];

                for (int r = 0; r < 3; ++r)
                    out[r] = juce::jlimit (0.0f, 1.0f, m[r][0] * in[0] + m[r][1] * in[1] + m[r][2] * in[2]);

                bits.setPixelColour (x, y, juce::Colour::fromFloatRGBA (out[0], out[1], out[2], px.getFloatAlpha()));
            }

        return image;
    }
}

juce::Image get (const juce::String& path)
{
    JUCE_ASSERT_MESSAGE_THREAD

    auto& c = *Cache::getInstance();

    if (const auto found = c.images.find (path); found != c.images.end())
        return found->second;

    juce::Image image;

    if (const auto entry = c.entries.find (path); entry != c.entries.end())
        if (std::unique_ptr<juce::InputStream> in (c.zip.createStreamForEntry (entry->second)); in != nullptr)
        {
            juce::MemoryBlock block;
            in->readIntoMemoryBlock (block);
            image = juce::ImageFileFormat::loadFrom (block.getData(), block.getSize());
        }

    if (image.isValid())
        image = image.convertedToFormat (juce::Image::ARGB);   // premultiplied ARGB, as Graphics draws fastest

    c.images[path] = image;   // a missing file is remembered too (asked once)
    return image;
}

juce::Image off (const juce::String& path)
{
    JUCE_ASSERT_MESSAGE_THREAD

    const auto key = "off:" + path;
    auto& images = cache();

    if (const auto found = images.find (key); found != images.end())
        return found->second;

    juce::Image made;

    if (const auto source = get (path); source.isValid())
        made = dimmed (source, theme::fx::colour::offBrightness, theme::fx::colour::offSaturation);

    images[key] = made;
    return made;
}

juce::Image frame (const juce::String& path, int k, int numFrames, bool isOff)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (numFrames <= 0 || k < 0 || k >= numFrames)
        return {};

    const auto strip = isOff ? off (path) : get (path);

    if (! strip.isValid())
        return {};

    // The frames are equal slices; getClippedImage shares the strip's pixels (no copy).
    const auto h = strip.getHeight() / numFrames;
    return strip.getClippedImage ({ 0, k * h, strip.getWidth(), h });
}

namespace
{
    juce::Image halve (const juce::Image& source)
    {
        const auto w = juce::jmax (1, source.getWidth() / 2), h = juce::jmax (1, source.getHeight() / 2);
        juce::Image made (juce::Image::ARGB, w, h, true);
        const juce::Image::BitmapData in (source, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData out (made, juce::Image::BitmapData::writeOnly);

        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                // Premultiplied channels average straight (alpha-correct).
                int sum[4] {};

                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx)
                    {
                        const auto* p = reinterpret_cast<const juce::PixelARGB*> (in.getPixelPointer (juce::jmin (2 * x + dx, source.getWidth() - 1),
                                                                                                         juce::jmin (2 * y + dy, source.getHeight() - 1)));
                        sum[0] += p->getAlpha(); sum[1] += p->getRed(); sum[2] += p->getGreen(); sum[3] += p->getBlue();
                    }

                auto* q = reinterpret_cast<juce::PixelARGB*> (out.getPixelPointer (x, y));
                q->setARGB ((juce::uint8) ((sum[0] + 2) / 4), (juce::uint8) ((sum[1] + 2) / 4), (juce::uint8) ((sum[2] + 2) / 4), (juce::uint8) ((sum[3] + 2) / 4));
            }

        return made;
    }
}

juce::Image halved (const juce::String& path, int level, bool isOff)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (level <= 0)
        return isOff ? off (path) : get (path);

    const auto key = juce::String (isOff ? "off:" : "") + path + "@" + juce::String (level);
    auto& images = cache();

    if (const auto found = images.find (key); found != images.end())
        return found->second;

    juce::Image made;

    if (const auto above = halved (path, level - 1, isOff); above.isValid())
        made = halve (above);

    images[key] = made;
    return made;
}

int levelFor (int sourceWidth, float deviceWidth) noexcept
{
    auto level = 0;

    while (deviceWidth > 0.0f && (float) (sourceWidth >> (level + 1)) >= deviceWidth && level < 8)
        ++level;

    return level;
}

juce::StringArray names()
{
    juce::StringArray all;

    for (const auto& [name, index] : Cache::getInstance()->entries)
        if (name.endsWith (".png") || name.endsWith (".webp"))
            all.add (name);

    all.sort (false);
    return all;
}

void clearCache()
{
    JUCE_ASSERT_MESSAGE_THREAD
    cache().clear();
}

int numCached()
{
    return (int) cache().size();
}

} // namespace encore::kit::fxArt
