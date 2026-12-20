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
#include <QtMath>
#include <QDebug>

// Emoji asset lookup: canonical sequence (hex codepoints joined with '-', FE0F
// stripped) -> Twemoji PNG file name. Built once and never mutated.
static const QHash<QString, QString> &assetLookup()
{
    static QHash<QString, QString> lookup;
    if (lookup.isEmpty()) {
        lookup.reserve(kEmojiAssetCount);
        QString prefix;
        for (int i = 0; i < kEmojiAssetCount; ++i)
            lookup.insert(QLatin1String(kEmojiAssets[i].canonical), QLatin1String(kEmojiAssets[i].file));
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

bool EmojiText::isEmojiCandidate(uint cp)
{
    return cp >= 0x2000 || cp == 0x00a9 || cp == 0x00ae || cp == 0x2122;
}

bool EmojiText::lookupAsset(const QString &canonical, QString *file)
{
    const QHash<QString, QString> &lookup = assetLookup();
    QHash<QString, QString>::const_iterator it = lookup.constFind(canonical);
    if (it == lookup.constEnd())
        return false;
    if (file)
        *file = it.value();
    return true;
}

QImage EmojiText::emojiImage(const QString &file)
{
    return loadEmojiPng(file);
}

// Returns the Twemoji asset file for an emoji starting at text[pos], or an
// empty string. Matches the longest known sequence at that position.
QString EmojiText::canonicalCode(const QString &text, int pos, int *length)
{
    *length = 0;
    if (pos < 0 || pos >= text.size())
        return QString();
    const QVector<uint> ucs4 = text.mid(pos, 48).toUcs4();
    const int maxCps = qMin(ucs4.size(), 10);
    QStringList parts;
    QString bestFile;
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
        QString file;
        if (lookupAsset(parts.join(QLatin1Char('-')), &file)) {
            bestFile = file;
            bestUtf16 = utf16;
        }
    }
    if (bestUtf16 == 0)
        return QString();
    *length = bestUtf16;
    return bestFile;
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
{
    setFlag(QQuickItem::ItemHasContents, true);
    setAcceptedMouseButtons(Qt::NoButton);
}

void EmojiText::markDirty()
{
    _dirty.storeRelease(1);
    update();
}

void EmojiText::componentComplete()
{
    QQuickItem::componentComplete();
    updateImplicitSize();
    markDirty();
}

void EmojiText::setText(const QString &text)
{
    if (_text == text)
        return;
    _text = text;
    const bool hasLinks = text.contains(QLatin1String("<a "), Qt::CaseInsensitive)
            || text.contains(QLatin1String("href"), Qt::CaseInsensitive);
    setAcceptedMouseButtons(hasLinks ? Qt::LeftButton : Qt::NoButton);
    updateImplicitSize();
    markDirty();
    emit textChanged();
}

void EmojiText::setColor(const QColor &color)
{
    if (_color == color)
        return;
    _color = color;
    markDirty();
    emit colorChanged();
}

void EmojiText::setFont(const QFont &font)
{
    if (_font == font)
        return;
    _font = font;
    updateImplicitSize();
    markDirty();
    emit fontChanged();
}

void EmojiText::setElide(int elide)
{
    if (_elide == elide)
        return;
    _elide = elide;
    markDirty();
    emit elideChanged();
}

void EmojiText::setWrapMode(int wrapMode)
{
    if (_wrapMode == wrapMode)
        return;
    _wrapMode = wrapMode;
    updateImplicitSize();
    markDirty();
    emit wrapModeChanged();
}

void EmojiText::setHorizontalAlignment(int align)
{
    if (_hAlign == align)
        return;
    _hAlign = align;
    markDirty();
    emit horizontalAlignmentChanged();
}

void EmojiText::setVerticalAlignment(int align)
{
    if (_vAlign == align)
        return;
    _vAlign = align;
    markDirty();
    emit verticalAlignmentChanged();
}

void EmojiText::setLineHeightMode(int mode)
{
    if (_lineHeightMode == mode)
        return;
    _lineHeightMode = mode;
    markDirty();
    emit lineHeightModeChanged();
}

void EmojiText::setLineHeight(qreal lineHeight)
{
    if (qFuzzyCompare(_lineHeight, lineHeight))
        return;
    _lineHeight = lineHeight;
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

void EmojiText::addImageResources(QTextDocument &doc, const QString &html)
{
    int pos = 0;
    while ((pos = html.indexOf(QLatin1String("emojitw://"), pos)) >= 0) {
        int end = pos + 10;
        while (end < html.size() && html.at(end) != QLatin1Char('"'))
            ++end;
        const QString file = html.mid(pos + 10, end - pos - 10);
        const QImage img = emojiImage(file);
        if (!img.isNull())
            doc.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("emojitw://") + file), img);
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
            const QString file = canonicalCode(text, i, &len);
            if (!file.isEmpty() && len > 0) {
                QString segment = text.mid(lastEmit, i - lastEmit);
                if (!rich) {
                    segment.replace(QLatin1Char('\n'), QLatin1String("<br />"));
                    segment = segment.toHtmlEscaped();
                }
                out += segment;
                out += QStringLiteral("<img src=\"emojitw://%1\" width=\"%2\" height=\"%2\" />")
                        .arg(file).arg(emojiSize);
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
                const QString file = canonicalCode(_text, i, &len);
                if (!file.isEmpty() && len > 0) {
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
    addImageResources(doc, html);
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
    addImageResources(doc, html);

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
            addImageResources(doc, elidedHtml);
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
    if (width() <= 0 || height() <= 0) {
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
