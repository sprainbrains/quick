#ifndef EMOJITEXT_H
#define EMOJITEXT_H

#include <QQuickItem>
#include <QFont>
#include <QColor>
#include <QAtomicInt>
#include <QHash>
#include <QImage>

class QTextDocument;
class QQuickItem;

// Drop-in replacement for QML Text that renders Unicode emoji as color
// Twemoji glyphs (COLR/CPAL font rasterized through FreeType).
//
// Text without emoji is rendered by an internal native QML Text child
// (shared glyph atlas, native elide/wrap/links), so the common case keeps
// the same performance as a plain QML Text. Only text that actually contains
// emoji falls back to the rasterized QPainter/QTextDocument path that embeds
// the color emoji glyphs.
class EmojiText : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(int elide READ elide WRITE setElide NOTIFY elideChanged)
    Q_PROPERTY(int wrapMode READ wrapMode WRITE setWrapMode NOTIFY wrapModeChanged)
    Q_PROPERTY(int horizontalAlignment READ horizontalAlignment WRITE setHorizontalAlignment NOTIFY horizontalAlignmentChanged)
    Q_PROPERTY(int verticalAlignment READ verticalAlignment WRITE setVerticalAlignment NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(int lineHeightMode READ lineHeightMode WRITE setLineHeightMode NOTIFY lineHeightModeChanged)
    Q_PROPERTY(qreal lineHeight READ lineHeight WRITE setLineHeight NOTIFY lineHeightChanged)
    // Numeric values match QtQuick Text.* enums used in QML.
    Q_ENUMS(Enums)

public:
    enum Enums {
        ElideNone = 0,
        ElideLeft = 1,
        ElideRight = 2,
        ElideMiddle = 3,
        NoWrap = 0,
        WordWrap = 1,
        WrapAnywhere = 3,
        WrapAtWordBoundaryOrAnywhere = 4,
        Wrap = WrapAtWordBoundaryOrAnywhere,
        AlignLeft = 0x01,
        AlignRight = 0x02,
        AlignHCenter = 0x04,
        AlignJustify = 0x08,
        AlignTop = 0x20,
        AlignBottom = 0x40,
        AlignVCenter = 0x80,
        ProportionalHeight = 0,
        FixedHeight = 1
    };

    explicit EmojiText(QQuickItem *parent = 0);

    QString text() const { return _text; }
    void setText(const QString &text);

    QColor color() const { return _color; }
    void setColor(const QColor &color);

    QFont font() const { return _font; }
    void setFont(const QFont &font);

    int elide() const { return _elide; }
    void setElide(int elide);

    int wrapMode() const { return _wrapMode; }
    void setWrapMode(int wrapMode);

    int horizontalAlignment() const { return _hAlign; }
    void setHorizontalAlignment(int align);

    int verticalAlignment() const { return _vAlign; }
    void setVerticalAlignment(int align);

    int lineHeightMode() const { return _lineHeightMode; }
    void setLineHeightMode(int mode);

    qreal lineHeight() const { return _lineHeight; }
    void setLineHeight(qreal lineHeight);

signals:
    void textChanged();
    void colorChanged();
    void fontChanged();
    void elideChanged();
    void wrapModeChanged();
    void horizontalAlignmentChanged();
    void verticalAlignmentChanged();
    void lineHeightModeChanged();
    void lineHeightChanged();
    void linkActivated(const QString &link);

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) Q_DECL_OVERRIDE;
    void geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry) Q_DECL_OVERRIDE;
    void componentComplete() Q_DECL_OVERRIDE;
    void mousePressEvent(QMouseEvent *event) Q_DECL_OVERRIDE;
    void mouseReleaseEvent(QMouseEvent *event) Q_DECL_OVERRIDE;

private:
    QString _text;
    QColor _color;
    QFont _font;
    int _elide;
    int _wrapMode;
    int _hAlign;
    int _vAlign;
    int _lineHeightMode;
    qreal _lineHeight;
    QString _activeLink;
    QAtomicInt _dirty;
    QQuickItem *_nativeText;
    bool _needsEmojiRaster;
    bool _nativeCreationPending;

    void markDirty();
    void updateImplicitSize();
    void syncNativeText();
    void ensureNativeText();
    void updateNativeGeometry();
    void applyToNativeText();
private slots:
    void onNativeImplicitSizeChanged();
    void createNativeText();
private:
    QString richHtml(const QString &text, bool *hasEmoji) const;
    static int canonicalAsset(const QString &text, int pos, int *length);
    static int lookupAsset(const QString &canonical);
    static QImage emojiImage(int asset, int pixelSize);
    static bool isRichText(const QString &text);
    static bool isEmojiCandidate(uint cp);
    static bool containsEmoji(const QString &text);
    static void addImageResources(QTextDocument &doc, const QString &html, qreal dpr);
    static void configureDocument(QTextDocument &doc, const QFont &font, int wrapMode, int hAlign);
    QImage renderImage(const QSize &size, qreal dpr) const;
    QString anchorAt(const QPointF &pos) const;
};

#endif // EMOJITEXT_H
