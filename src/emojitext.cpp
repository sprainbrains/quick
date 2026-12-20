#include "emojitext.h"
#include "emojidata.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QAbstractTextDocumentLayout>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextOption>
#include <QTextBlock>
#include <QTextFrame>
#include <QTextFragment>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QHash>
#include <QImage>
#include <QFile>
#include <QSGSimpleTextureNode>
#include <QQuickWindow>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlContext>
#include <QMutex>
#include <QMutexLocker>
#include <QtMath>
#include <QDebug>

#ifdef KG_HAVE_FREETYPE
#include <QLibrary>
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

// Emoji asset lookup: canonical sequence (hex codepoints joined with '-', FE0F
// stripped) -> index in kEmojiAssets. Built once and never mutated.
static const QHash<QString, int> &assetLookup()
{
    static QHash<QString, int> lookup;
    if (lookup.isEmpty()) {
        lookup.reserve(kEmojiAssetCount);
        for (int i = 0; i < kEmojiAssetCount; ++i)
            lookup.insert(QLatin1String(kEmojiAssets[i].canonical), i);
    }
    return lookup;
}

static QImage loadEmojiPng(const QString &file)
{
    static QHash<QString, QImage> cache;
    QHash<QString, QImage>::const_iterator it = cache.constFind(file);
    if (it != cache.constEnd())
        return it.value();
    const QImage img(QStringLiteral(":/emoji/emoji/") + file + QStringLiteral(".png"));
    if (img.isNull())
        qWarning() << "EmojiText: missing emoji asset" << file;
    cache.insert(file, img);
    return img;
}

#ifdef KG_HAVE_FREETYPE
// FreeType is loaded at runtime so the package does not link against
// libfreetype.so.6, which the Aurora security profile rejects as an import.
typedef FT_Error (*FtInitFreeType)(FT_Library *);
typedef FT_Error (*FtDoneFreeType)(FT_Library);
typedef FT_Error (*FtNewMemoryFace)(FT_Library, const FT_Byte *, FT_Long, FT_Long, FT_Face *);
typedef FT_Error (*FtDoneFace)(FT_Face);
typedef FT_Error (*FtSetPixelSizes)(FT_Face, FT_UInt, FT_UInt);
typedef FT_Error (*FtLoadGlyph)(FT_Face, FT_UInt, FT_Int32);

// Rasterizes COLR glyphs of the bundled Twemoji Mozilla font through FreeType.
// Qt 5.6's own FreeType engine predates color glyph support, so emoji are
// rendered here as images and embedded into the text layout.
class EmojiFont
{
public:
    static EmojiFont *instance()
    {
        static EmojiFont *inst = 0;
        if (!inst)
            inst = new EmojiFont;
        return inst;
    }

    // pixelSize is the em box height in device pixels; returns a
    // pixelSize x pixelSize premultiplied ARGB image with the glyph aligned to
    // the font baseline.
    QImage render(unsigned short gid, int pixelSize)
    {
        if (!_ok || gid == 0 || pixelSize <= 0)
            return QImage();
        const quint64 key = (quint64(gid) << 32) | quint32(pixelSize);
        QMutexLocker locker(&_mutex);
        QHash<quint64, QImage>::const_iterator it = _cache.constFind(key);
        if (it != _cache.constEnd())
            return it.value();

        QImage image;
        if (_fnSetPixelSizes(_face, 0, pixelSize) == 0
                && _fnLoadGlyph(_face, gid, FT_LOAD_COLOR | FT_LOAD_RENDER) == 0) {
            FT_GlyphSlot slot = _face->glyph;
            const FT_Bitmap &bm = slot->bitmap;
            if (bm.pixel_mode == FT_PIXEL_MODE_BGRA && bm.buffer
                    && bm.width > 0 && bm.rows > 0) {
                QImage glyph(int(bm.width), int(bm.rows),
                             QImage::Format_ARGB32_Premultiplied);
                for (unsigned y = 0; y < bm.rows; ++y) {
                    const unsigned char *src = bm.buffer + y * bm.pitch;
                    QRgb *dst = reinterpret_cast<QRgb *>(glyph.scanLine(int(y)));
                    for (unsigned x = 0; x < bm.width; ++x) {
                        const unsigned char *px = src + x * 4;
                        dst[x] = qRgba(px[2], px[1], px[0], px[3]);
                    }
                }
                image = QImage(pixelSize, pixelSize,
                               QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                QPainter painter(&image);
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                const int baseline = qRound(qreal(_face->ascender) * pixelSize
                                            / _face->units_per_EM);
                const int left = slot->bitmap_left;
                const int top = baseline - slot->bitmap_top;
                if (left >= 0 && top >= 0
                        && left + int(bm.width) <= pixelSize
                        && top + int(bm.rows) <= pixelSize) {
                    painter.drawImage(left, top, glyph);
                } else {
                    // Family/ZWJ glyphs can exceed the em box by a pixel or
                    // two, and some glyphs have negative bearings; fit them
                    // inside the square cell preserving aspect ratio.
                    const qreal scale = qMin(qreal(pixelSize) / bm.width,
                                             qreal(pixelSize) / bm.rows);
                    const int w = qMax(1, qMin(pixelSize, qRound(bm.width * scale)));
                    const int h = qMax(1, qMin(pixelSize, qRound(bm.rows * scale)));
                    const int x = qBound(0, qRound(left * scale), pixelSize - w);
                    const int y = qBound(0, qRound(top * scale), pixelSize - h);
                    painter.drawImage(QRectF(x, y, w, h), glyph);
                }
                painter.end();
            }
        }
        if (_cache.size() >= 4096)
            _cache.clear();
        _cache.insert(key, image);
        return image;
    }

private:
    EmojiFont()
        : _ftLib(0)
        , _face(0)
        , _ok(false)
        , _fnInit(0)
        , _fnDone(0)
        , _fnNewMemoryFace(0)
        , _fnDoneFace(0)
        , _fnSetPixelSizes(0)
        , _fnLoadGlyph(0)
    {
        _library.setFileName(QStringLiteral("libfreetype.so.6"));
        if (!_library.load())
            _library.setFileName(QStringLiteral("libfreetype.so"));
        if (!_library.isLoaded()) {
            qWarning() << "EmojiText: failed to load FreeType";
            return;
        }
        _fnInit = (FtInitFreeType) _library.resolve("FT_Init_FreeType");
        _fnDone = (FtDoneFreeType) _library.resolve("FT_Done_FreeType");
        _fnNewMemoryFace = (FtNewMemoryFace) _library.resolve("FT_New_Memory_Face");
        _fnDoneFace = (FtDoneFace) _library.resolve("FT_Done_Face");
        _fnSetPixelSizes = (FtSetPixelSizes) _library.resolve("FT_Set_Pixel_Sizes");
        _fnLoadGlyph = (FtLoadGlyph) _library.resolve("FT_Load_Glyph");
        if (!_fnInit || !_fnDone || !_fnNewMemoryFace || !_fnDoneFace
                || !_fnSetPixelSizes || !_fnLoadGlyph) {
            qWarning() << "EmojiText: FreeType is missing required symbols";
            return;
        }
        if (_fnInit(&_ftLib) != 0) {
            _ftLib = 0;
            return;
        }
        QFile file(QStringLiteral(":/fonts/TwemojiMozilla.ttf"));
        if (!file.open(QIODevice::ReadOnly)) {
            qWarning() << "EmojiText: failed to open bundled emoji font";
            return;
        }
        _data = file.readAll();
        if (_data.isEmpty()
                || _fnNewMemoryFace(_ftLib,
                                    reinterpret_cast<const FT_Byte *>(_data.constData()),
                                    _data.size(), 0, &_face) != 0) {
            _face = 0;
            return;
        }
        if (!FT_HAS_COLOR(_face)) {
            qWarning() << "EmojiText: bundled emoji font has no color glyphs";
            _fnDoneFace(_face);
            _face = 0;
            return;
        }
        _ok = true;
    }

    ~EmojiFont()
    {
        if (_face && _fnDoneFace)
            _fnDoneFace(_face);
        if (_ftLib && _fnDone)
            _fnDone(_ftLib);
    }

    QLibrary _library;
    QByteArray _data;
    FT_Library _ftLib;
    FT_Face _face;
    bool _ok;
    FtInitFreeType _fnInit;
    FtDoneFreeType _fnDone;
    FtNewMemoryFace _fnNewMemoryFace;
    FtDoneFace _fnDoneFace;
    FtSetPixelSizes _fnSetPixelSizes;
    FtLoadGlyph _fnLoadGlyph;
    QMutex _mutex;
    QHash<quint64, QImage> _cache;
};
#endif // KG_HAVE_FREETYPE

bool EmojiText::isEmojiCandidate(uint cp)
{
    return cp >= 0x2000 || cp == 0x00a9 || cp == 0x00ae || cp == 0x2122
            || (cp >= 0x0030 && cp <= 0x0039) || cp == 0x0023 || cp == 0x002a;
}

int EmojiText::lookupAsset(const QString &canonical)
{
    const QHash<QString, int> &lookup = assetLookup();
    QHash<QString, int>::const_iterator it = lookup.constFind(canonical);
    if (it == lookup.constEnd())
        return -1;
    return it.value();
}

QImage EmojiText::emojiImage(int asset, int pixelSize)
{
    if (asset < 0 || asset >= kEmojiAssetCount || pixelSize <= 0)
        return QImage();
    const EmojiAsset &entry = kEmojiAssets[asset];
#ifdef KG_HAVE_FREETYPE
    if (entry.fontGid) {
        const QImage img = EmojiFont::instance()->render(entry.fontGid, pixelSize);
        if (!img.isNull())
            return img;
    }
#endif
    if (entry.fallback && entry.fallback[0])
        return loadEmojiPng(QLatin1String(entry.fallback));
    return QImage();
}

// Returns the index in kEmojiAssets of the emoji starting at text[pos], or -1.
// Matches the longest known sequence at that position.
int EmojiText::canonicalAsset(const QString &text, int pos, int *length)
{
    *length = 0;
    if (pos < 0 || pos >= text.size())
        return -1;
    const QVector<uint> ucs4 = text.mid(pos, 48).toUcs4();
    const int maxCps = qMin(ucs4.size(), 10);
    QStringList parts;
    int bestAsset = -1;
    int bestUtf16 = 0;
    int utf16 = 0;
    for (int i = 0; i < maxCps; ++i) {
        const uint cp = ucs4.at(i);
        if (i > 0) {
            // Emoji sequences only combine emoji base code points, VS16/VS15,
            // ZWJ, keycap, skin tone modifiers, gender signs and tag chars.
            const bool continuation = cp == 0xfe0f || cp == 0xfe0e || cp == 0x200d
                    || cp == 0x20e3 || cp == 0x2640 || cp == 0x2642
                    || cp == 0x2695 || cp == 0x2696 || cp == 0x2708
                    || cp == 0x27a1 || cp == 0x2b1b
                    || (cp >= 0x1f000 && cp <= 0x1faff)
                    || (cp >= 0xe0020 && cp <= 0xe007f);
            if (!continuation)
                break;
        }
        utf16 += (cp >= 0x10000) ? 2 : 1;
        if (cp != 0xfe0f && cp != 0xfe0e)
            parts << QString::number(cp, 16);
        if (parts.isEmpty())
            continue;
        const int asset = lookupAsset(parts.join(QLatin1Char('-')));
        if (asset >= 0) {
            bestAsset = asset;
            bestUtf16 = utf16;
        }
    }
    if (bestAsset < 0)
        return -1;
    *length = bestUtf16;
    return bestAsset;
}

EmojiText::EmojiText(QQuickItem *parent)
    : QQuickItem(parent)
    , _text()
    , _color(Qt::black)
    , _font()
    , _elide(ElideNone)
    , _wrapMode(NoWrap)
    , _hAlign(AlignLeft)
    , _vAlign(AlignTop)
    , _lineHeightMode(ProportionalHeight)
    , _lineHeight(1.0)
    , _activeLink()
    , _dirty(1)
    , _nativeText(0)
    , _needsEmojiRaster(false)
    , _nativeCreationPending(false)
{
    setFlag(QQuickItem::ItemHasContents, true);
    setAcceptedMouseButtons(Qt::NoButton);
}

void EmojiText::markDirty()
{
    _dirty.storeRelease(1);
    update();
}

bool EmojiText::containsEmoji(const QString &text)
{
    int i = 0;
    while (i < text.size()) {
        const uint cp = text.mid(i, 4).toUcs4().value(0, 0);
        if (isEmojiCandidate(cp)) {
            int len = 0;
            if (canonicalAsset(text, i, &len) >= 0 && len > 0)
                return true;
        }
        i += (cp >= 0x10000) ? 2 : 1;
    }
    return false;
}

void EmojiText::applyToNativeText()
{
    if (!_nativeText)
        return;
    _nativeText->setProperty("font", _font);
    _nativeText->setProperty("color", _color);
    _nativeText->setProperty("elide", _elide);
    _nativeText->setProperty("wrapMode", _wrapMode);
    _nativeText->setProperty("horizontalAlignment", _hAlign);
    _nativeText->setProperty("verticalAlignment", _vAlign);
    _nativeText->setProperty("lineHeightMode", _lineHeightMode);
    _nativeText->setProperty("lineHeight", _lineHeight);
    _nativeText->setX(0);
    _nativeText->setY(0);
}

void EmojiText::updateNativeGeometry()
{
    if (!_nativeText || _needsEmojiRaster)
        return;
    // Mirror the size of this item onto the native child only when the QML
    // code constrained it; otherwise let the native Text size itself and
    // adopt its implicit size below.
    if (widthValid())
        _nativeText->setProperty("width", width());
    if (heightValid())
        _nativeText->setProperty("height", height());
}

static QQmlComponent *nativeTextComponent(QQmlEngine *engine)
{
    static QHash<QQmlEngine *, QQmlComponent *> cache;
    QHash<QQmlEngine *, QQmlComponent *>::const_iterator it = cache.constFind(engine);
    if (it != cache.constEnd())
        return it.value();
    QQmlComponent *component = new QQmlComponent(engine);
    component->setData("import QtQuick 2.0\nText { }", QUrl());
    cache.insert(engine, component);
    return component;
}

void EmojiText::ensureNativeText()
{
    if (_nativeText)
        return;
    QQmlEngine *engine = qmlEngine(this);
    if (!engine || !qmlContext(this))
        return;
    // Creating a QML object re-enters the engine; do it after the current QML
    // instantiation completes. The component is tiny and already compiled.
    QQmlComponent *component = nativeTextComponent(engine);
    QObject *obj = component->create(qmlContext(this));
    _nativeText = qobject_cast<QQuickItem *>(obj);
    if (!_nativeText)
        return;
    _nativeText->setParentItem(this);
    _nativeText->setVisible(false);
    QObject::connect(_nativeText, SIGNAL(linkActivated(QString)),
                     this, SIGNAL(linkActivated(QString)));
    QObject::connect(_nativeText, SIGNAL(implicitWidthChanged()),
                     this, SLOT(onNativeImplicitSizeChanged()));
    QObject::connect(_nativeText, SIGNAL(implicitHeightChanged()),
                     this, SLOT(onNativeImplicitSizeChanged()));
}

void EmojiText::syncNativeText()
{
    if (!_needsEmojiRaster) {
        if (!_nativeText) {
            // Defer native Text creation to the next event loop turn so we
            // never create objects while the QML engine is still loading the
            // surrounding document.
            if (!_nativeCreationPending) {
                _nativeCreationPending = true;
                QMetaObject::invokeMethod(this, "createNativeText", Qt::QueuedConnection);
            }
            return;
        }
        _nativeText->setVisible(true);
        applyToNativeText();
        _nativeText->setProperty("textFormat",
                                 isRichText(_text) ? 2 : 0); // RichText : PlainText
        _nativeText->setProperty("text", _text);
        updateNativeGeometry();
        onNativeImplicitSizeChanged();
    } else if (_nativeText) {
        _nativeText->setVisible(false);
    }
}

void EmojiText::createNativeText()
{
    _nativeCreationPending = false;
    if (_needsEmojiRaster || !isComponentComplete())
        return;
    ensureNativeText();
    if (!_nativeText)
        return;
    _nativeText->setVisible(true);
    applyToNativeText();
    _nativeText->setProperty("textFormat",
                             isRichText(_text) ? 2 : 0);
    _nativeText->setProperty("text", _text);
    updateNativeGeometry();
    onNativeImplicitSizeChanged();
}

void EmojiText::onNativeImplicitSizeChanged()
{
    if (!_nativeText || _needsEmojiRaster || !isComponentComplete())
        return;
    updateImplicitSize();
}

void EmojiText::componentComplete()
{
    QQuickItem::componentComplete();
    _needsEmojiRaster = containsEmoji(_text);
    if (_needsEmojiRaster) {
        const bool hasLinks = _text.contains(QLatin1String("<a "), Qt::CaseInsensitive)
                || _text.contains(QLatin1String("href"), Qt::CaseInsensitive);
        setAcceptedMouseButtons(hasLinks ? Qt::LeftButton : Qt::NoButton);
    }
    syncNativeText();
    updateImplicitSize();
    markDirty();
}

void EmojiText::setText(const QString &text)
{
    if (_text == text)
        return;
    _text = text;
    _needsEmojiRaster = containsEmoji(_text);
    if (!isComponentComplete()) {
        emit textChanged();
        return;
    }
    const bool hasLinks = text.contains(QLatin1String("<a "), Qt::CaseInsensitive)
            || text.contains(QLatin1String("href"), Qt::CaseInsensitive);
    setAcceptedMouseButtons(_needsEmojiRaster && hasLinks ? Qt::LeftButton : Qt::NoButton);
    syncNativeText();
    updateImplicitSize();
    markDirty();
    emit textChanged();
}

void EmojiText::setColor(const QColor &color)
{
    if (_color == color)
        return;
    _color = color;
    if (_nativeText)
        _nativeText->setProperty("color", color);
    markDirty();
    emit colorChanged();
}

void EmojiText::setFont(const QFont &font)
{
    if (_font == font)
        return;
    _font = font;
    if (_nativeText)
        _nativeText->setProperty("font", font);
    updateImplicitSize();
    markDirty();
    emit fontChanged();
}

void EmojiText::setElide(int elide)
{
    if (_elide == elide)
        return;
    _elide = elide;
    if (_nativeText)
        _nativeText->setProperty("elide", elide);
    markDirty();
    emit elideChanged();
}

void EmojiText::setWrapMode(int wrapMode)
{
    if (_wrapMode == wrapMode)
        return;
    _wrapMode = wrapMode;
    if (_nativeText)
        _nativeText->setProperty("wrapMode", wrapMode);
    updateImplicitSize();
    markDirty();
    emit wrapModeChanged();
}

void EmojiText::setHorizontalAlignment(int align)
{
    if (_hAlign == align)
        return;
    _hAlign = align;
    if (_nativeText)
        _nativeText->setProperty("horizontalAlignment", align);
    markDirty();
    emit horizontalAlignmentChanged();
}

void EmojiText::setVerticalAlignment(int align)
{
    if (_vAlign == align)
        return;
    _vAlign = align;
    if (_nativeText)
        _nativeText->setProperty("verticalAlignment", align);
    markDirty();
    emit verticalAlignmentChanged();
}

void EmojiText::setLineHeightMode(int mode)
{
    if (_lineHeightMode == mode)
        return;
    _lineHeightMode = mode;
    if (_nativeText)
        _nativeText->setProperty("lineHeightMode", mode);
    markDirty();
    emit lineHeightModeChanged();
}

void EmojiText::setLineHeight(qreal lineHeight)
{
    if (qFuzzyCompare(_lineHeight, lineHeight))
        return;
    _lineHeight = lineHeight;
    if (_nativeText)
        _nativeText->setProperty("lineHeight", lineHeight);
    markDirty();
    emit lineHeightChanged();
}

bool EmojiText::isRichText(const QString &text)
{
    return Qt::mightBeRichText(text);
}

void EmojiText::configureDocument(QTextDocument &doc, const QFont &font, int wrapMode, int hAlign)
{
    doc.setDocumentMargin(0);
    doc.setDefaultFont(font);
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapMode(wrapMode));
    opt.setAlignment((Qt::Alignment)hAlign);
    opt.setUseDesignMetrics(true);
    doc.setDefaultTextOption(opt);
}

void EmojiText::addImageResources(QTextDocument &doc, const QString &html, qreal dpr)
{
    int pos = 0;
    while ((pos = html.indexOf(QLatin1String("emojitw://"), pos)) >= 0) {
        if (pos == 0 || html.at(pos - 1) != QLatin1Char('"')) {
            pos += 10;
            continue;
        }
        int end = pos + 10;
        while (end < html.size() && html.at(end) != QLatin1Char('"'))
            ++end;
        const QString token = html.mid(pos + 10, end - pos - 10);
        const int slash = token.indexOf(QLatin1Char('/'));
        bool ok = false;
        const int asset = token.left(slash).toInt(&ok);
        if (ok && slash > 0) {
            const int logicalSize = token.mid(slash + 1).toInt(&ok);
            if (ok && logicalSize > 0) {
                const int pixelSize = qMax(1, qRound(logicalSize * dpr));
                const QImage img = emojiImage(asset, pixelSize);
                if (!img.isNull()) {
                    doc.addResource(QTextDocument::ImageResource,
                                    QUrl(QStringLiteral("emojitw://") + token), img);
                }
            }
        }
        pos = end;
    }
}

// Converts plain text or rich HTML into HTML with emoji replaced by inline
// image tags (emojitw://<file>). Escapes plain text.
QString EmojiText::richHtml(const QString &text, bool *hasEmoji) const
{
    *hasEmoji = false;
    if (text.isEmpty())
        return QString();
    const int emojiSize = qMax(1, qRound(_font.pixelSize() * 1.12));
    QString out;
    out.reserve(text.size() + 64);

    const bool rich = isRichText(text);

    int lastEmit = 0;
    int i = 0;
    while (i < text.size()) {
        if (rich && text.at(i) == QLatin1Char('<')) {
            int end = text.indexOf(QLatin1Char('>'), i);
            if (end < 0) {
                i = text.size();
                break;
            }
            out += text.mid(lastEmit, i - lastEmit);
            out += text.mid(i, end - i + 1);
            i = end + 1;
            lastEmit = i;
            continue;
        }
        const uint cp = text.mid(i, 4).toUcs4().value(0, 0);
        if (isEmojiCandidate(cp)) {
            int len = 0;
            const int asset = canonicalAsset(text, i, &len);
            if (asset >= 0 && len > 0) {
                QString segment = text.mid(lastEmit, i - lastEmit);
                if (!rich) {
                    segment.replace(QLatin1Char('\n'), QLatin1String("<br />"));
                    segment = segment.toHtmlEscaped();
                }
                out += segment;
                out += QStringLiteral("<img src=\"emojitw://%1/%2\" width=\"%2\" height=\"%2\" style=\"vertical-align: middle\" />")
                        .arg(asset).arg(emojiSize);
                *hasEmoji = true;
                i += len;
                lastEmit = i;
                continue;
            }
        }
        // skip continuation of a surrogate pair
        if (cp >= 0x10000)
            i += 2;
        else
            ++i;
    }
    if (rich) {
        out += text.mid(lastEmit);
    } else {
        QString tail = text.mid(lastEmit);
        tail.replace(QLatin1Char('\n'), QLatin1String("<br />"));
        out += tail.toHtmlEscaped();
    }
    return out;
}

void EmojiText::updateImplicitSize()
{
    if (!isComponentComplete())
        return;
    if (!_needsEmojiRaster && _nativeText) {
        const qreal w = _nativeText->property("implicitWidth").toReal();
        const qreal h = _nativeText->property("implicitHeight").toReal();
        if (!qFuzzyCompare(implicitWidth(), w))
            setImplicitWidth(w);
        if (!qFuzzyCompare(implicitHeight(), h))
            setImplicitHeight(h);
        return;
    }
    const QFontMetricsF fm(_font);
    if (_text.isEmpty()) {
        setImplicitWidth(0);
        setImplicitHeight(qCeil(fm.height()));
        return;
    }
    if (_wrapMode == NoWrap && !isRichText(_text) && !_text.contains(QLatin1Char('\n'))) {
        // Measure mixed text/emoji runs without creating a QTextDocument.
        qreal w = 0;
        int i = 0;
        const int emojiW = qRound(_font.pixelSize() * 1.12);
        while (i < _text.size()) {
            const uint cp = _text.mid(i, 4).toUcs4().value(0, 0);
            if (isEmojiCandidate(cp)) {
                int len = 0;
                const int asset = canonicalAsset(_text, i, &len);
                if (asset >= 0 && len > 0) {
                    w += emojiW;
                    i += len;
                    continue;
                }
            }
            const int clen = (cp >= 0x10000) ? 2 : 1;
            w += fm.width(_text.mid(i, clen));
            i += clen;
        }
        setImplicitWidth(w);
        setImplicitHeight(qCeil(fm.height()));
        return;
    }
    setImplicitWidth(0);
    if (_wrapMode == NoWrap) {
        bool hasEmoji = false;
        const QString html = richHtml(_text, &hasEmoji);
        QTextDocument doc;
        configureDocument(doc, _font, NoWrap, _hAlign);
        doc.setHtml(html);
        setImplicitWidth(qCeil(doc.idealWidth()));
        setImplicitHeight(qCeil(doc.size().height()));
    }
}

void EmojiText::geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChanged(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        if (!_needsEmojiRaster && _nativeText) {
            updateNativeGeometry();
            return;
        }
        if (width() > 0) {
            if (_wrapMode != NoWrap || isRichText(_text) || _text.contains(QLatin1Char('\n'))) {
                bool hasEmoji = false;
                const QString html = richHtml(_text, &hasEmoji);
                QTextDocument doc;
                configureDocument(doc, _font, _wrapMode, _hAlign);
                doc.setHtml(html);
                doc.setTextWidth(width());
                const qreal h = qCeil(doc.size().height());
                if (!qFuzzyCompare(implicitHeight(), h))
                    setImplicitHeight(h);
            }
        }
        markDirty();
    }
}

QString EmojiText::anchorAt(const QPointF &pos) const
{
    if (!isRichText(_text))
        return QString();
    bool hasEmoji = false;
    const QString html = richHtml(_text, &hasEmoji);
    QTextDocument doc;
    configureDocument(doc, _font, _wrapMode, _hAlign);
    doc.setHtml(html);
    doc.setTextWidth(width() > 0 ? width() : doc.idealWidth());
    const qreal docH = doc.size().height();
    qreal dy = 0;
    if (_vAlign & AlignVCenter)
        dy = (height() - docH) / 2;
    else if (_vAlign & AlignBottom)
        dy = height() - docH;
    else if (_vAlign & AlignTop)
        dy = 0;
    return doc.documentLayout()->anchorAt(pos - QPointF(0, dy));
}

void EmojiText::mousePressEvent(QMouseEvent *event)
{
    const QString link = anchorAt(event->localPos());
    if (link.isEmpty()) {
        event->setAccepted(false);
        return;
    }
    _activeLink = link;
}

void EmojiText::mouseReleaseEvent(QMouseEvent *event)
{
    const QString link = anchorAt(event->localPos());
    if (!link.isEmpty() && link == _activeLink) {
        _activeLink.clear();
        emit linkActivated(link);
    } else {
        event->setAccepted(false);
    }
}

static void drawPlainSingleLine(QPainter *p, const QRectF &rect, const QString &text, const QFont &font,
                                const QColor &color, int elide, int hAlign, int vAlign, qreal width)
{
    QFontMetricsF fm(font);
    QString drawText = text;
    if (elide != EmojiText::ElideNone && width > 0) {
        Qt::TextElideMode mode = Qt::ElideNone;
        if (elide == EmojiText::ElideLeft)
            mode = Qt::ElideLeft;
        else if (elide == EmojiText::ElideRight)
            mode = Qt::ElideRight;
        else if (elide == EmojiText::ElideMiddle)
            mode = Qt::ElideMiddle;
        drawText = fm.elidedText(text, mode, width);
    }
    const qreal textW = fm.width(drawText);
    qreal x = rect.left();
    if (hAlign & EmojiText::AlignHCenter)
        x = rect.left() + (rect.width() - textW) / 2;
    else if (hAlign & EmojiText::AlignRight)
        x = rect.left() + rect.width() - textW;
    const qreal textH = fm.height();
    qreal baseline = rect.top() + fm.ascent();
    if (vAlign & EmojiText::AlignVCenter)
        baseline = rect.top() + (rect.height() - textH) / 2 + fm.ascent();
    else if (vAlign & EmojiText::AlignBottom)
        baseline = rect.top() + rect.height() - fm.descent();
    p->setFont(font);
    p->setPen(color);
    p->drawText(QPointF(x, baseline), drawText);
}

QImage EmojiText::renderImage(const QSize &size, qreal dpr) const
{
    const QSize pxSize(qMax(1, qCeil(size.width() * dpr)), qMax(1, qCeil(size.height() * dpr)));
    QImage image(pxSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    image.setDevicePixelRatio(dpr);
    if (size.width() <= 0 || size.height() <= 0 || _text.isEmpty())
        return image;

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.scale(1.0 / dpr, 1.0 / dpr);

    const QRectF rect(0, 0, size.width(), size.height());
    const bool rich = isRichText(_text);
    bool hasEmoji = false;
    const QString html = richHtml(_text, &hasEmoji);

    if (!hasEmoji && !rich && _wrapMode == NoWrap && !_text.contains(QLatin1Char('\n'))) {
        drawPlainSingleLine(&p, rect, _text, _font, _color, _elide, _hAlign, _vAlign, size.width());
        p.end();
        return image;
    }

    if (!hasEmoji && !rich) {
        // Wrapped or multi-line plain text without emoji: fast QTextLayout path.
        QTextLayout layout(_text, _font);
        QTextOption opt;
        opt.setWrapMode(QTextOption::WrapMode(_wrapMode));
        opt.setAlignment((Qt::Alignment)_hAlign);
        opt.setUseDesignMetrics(true);
        layout.setTextOption(opt);
        layout.beginLayout();
        QList<QPair<QTextLine, qreal> > lines;
        qreal y = 0;
        while (true) {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(size.width());
            lines.append(qMakePair(line, y));
            y += line.height();
        }
        layout.endLayout();
        const qreal totalH = y;
        qreal yoff = 0;
        if (_vAlign & AlignVCenter)
            yoff = (size.height() - totalH) / 2;
        else if (_vAlign & AlignBottom)
            yoff = size.height() - totalH;
        p.setPen(_color);
        for (int i = 0; i < lines.size(); ++i)
            lines.at(i).first.draw(&p, QPointF(0, yoff + lines.at(i).second));
        p.end();
        return image;
    }

    // Rich text and/or emoji: QTextDocument renders formatted text and inline
    // emoji images in one pass.
    QTextDocument doc;
    configureDocument(doc, _font, _wrapMode, _hAlign);
    doc.setHtml(html);
    addImageResources(doc, html, dpr);

    const qreal availW = size.width();
    if (_wrapMode != NoWrap) {
        doc.setTextWidth(availW);
    } else {
        const qreal ideal = doc.idealWidth();
        if (_elide != ElideNone && availW > 0 && ideal > availW) {
            // Binary search a prefix of the plain text that fits with an
            // ellipsis, then rebuild with emoji replacement only once.
            QString ellipsis = QString::fromUtf8("\xE2\x80\xA6");
            int lo = 0, hi = _text.size() - 1;
            while (lo < hi) {
                const int mid = (lo + hi + 1) / 2;
                int cut = mid;
                if (cut > 0 && cut < _text.size() && _text.at(cut).isLowSurrogate())
                    --cut;
                bool dummy = false;
                QTextDocument tmp;
                configureDocument(tmp, _font, NoWrap, _hAlign);
                tmp.setHtml(richHtml(_text.left(cut) + ellipsis, &dummy));
                if (tmp.idealWidth() <= availW)
                    lo = mid;
                else
                    hi = cut - 1;
            }
            int cut = lo;
            if (cut > 0 && cut < _text.size() && _text.at(cut).isLowSurrogate())
                --cut;
            bool dummy = false;
            const QString elidedHtml = richHtml(_text.left(cut) + ellipsis, &dummy);
            doc.setHtml(elidedHtml);
            addImageResources(doc, elidedHtml, dpr);
        }
        doc.setTextWidth(doc.idealWidth());
    }

    const qreal docH = doc.size().height();
    qreal y = 0;
    if (_vAlign & AlignVCenter)
        y = (size.height() - docH) / 2;
    else if (_vAlign & AlignBottom)
        y = size.height() - docH;

    QAbstractTextDocumentLayout::PaintContext ctx;
    ctx.palette.setColor(QPalette::Text, _color);
    ctx.palette.setColor(QPalette::WindowText, _color);
    p.save();
    p.translate(0, y);
    doc.documentLayout()->draw(&p, ctx);
    p.restore();
    p.end();
    return image;
}

QSGNode *EmojiText::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    Q_UNUSED(data);
    if (!_needsEmojiRaster || width() <= 0 || height() <= 0) {
        delete oldNode;
        return 0;
    }
    QSGSimpleTextureNode *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (!node) {
        node = new QSGSimpleTextureNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        _dirty.storeRelease(1);
    }
    if (_dirty.fetchAndStoreOrdered(0) || !node->texture()) {
        qreal dpr = 1.0;
        if (window())
            dpr = window()->effectiveDevicePixelRatio();
        const QSize size(qRound(width()), qRound(height()));
        const QImage img = renderImage(size, dpr);
        node->setTexture(window()->createTextureFromImage(img, QQuickWindow::TextureHasAlphaChannel));
        node->setRect(QRectF(0, 0, width(), height()));
    }
    return node;
}
