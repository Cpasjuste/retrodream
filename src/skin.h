//
// Created by cpasjuste on 11/02/2021.
//

#ifndef RETRODREAM_SKIN_H
#define RETRODREAM_SKIN_H

#include <vector>
#include "cross2d/skeleton/config.h"
#include "retroio.h"

#define FONT_SIZE 18
#define CORNER_RADIUS 4
// points per rounded corner: enough for small corners, vertices are expensive on dreamcast
#define CORNER_POINTS 5

#define SKIN_DEFAULT "default"
#define SKIN_NEON "neon"

///
/// A skin is a configuration file (RD/skins/<name>.cfg) describing the ui layout (shapes),
/// colors, texts and effects. Built-in skins ("default", "neon") provide default values,
/// which are overridden by the skin configuration file if it exists (allowing users to tweak them).
/// Any other "RD/skins/<name>.cfg" file is a user skin (based on "default" values).
/// Skin images are searched in "RD/skins/<name>/", then in romfs "skin/" directory.
///
class Skin : public c2d::config::Config {

public:
    enum TweenType {
        Alpha = 0,
        Scale = 1
    };

    enum Id {
        BackgroundShape,
        LogoShape,
        FilerShape,
        FilerHighlightShape,
        FilerPathShape,
        FilerBarText,
        FilerTextSpacing,
        FilerFileText,
        FilerDirText,
        PreviewImageShape,
        PreviewVideoShape,
        HelpShape,
        MenuShape,
        MenuLeftText,
        MenuRightText,
        MenuHighlightShape,
        Colors,
        Effects
    };

    // "colors" group options
    enum ColorId {
        ColorTitle = 100,
        ColorTitleOutline,
        ColorTextOutline,
        ColorHelpText,
        ColorDebugText,
        ColorBlur,
        ColorSuccess,
        ColorError,
        ColorTypeCdi,
        ColorTypeGdi,
        ColorTypeOpt,
        ColorTypeIso,
        ColorTypeDir,
        ColorDialog,
        ColorDialogOutline,
        ColorDialogText,
        ColorDialogTitle,
        ColorButton,
        ColorButtonOutline,
        ColorButtonSelectedOutline,
        ColorCredits,
        ColorCreditsOutline,
        ColorCreditsText,
        ColorCreditsAccent
    };

    // "effects" group options
    enum EffectId {
        EffectGlowColor = 200,
        EffectGlowDuration
    };

    class CustomShape {
    public:
        c2d::FloatRect rect;
        int corners_radius = 0;
        c2d::Origin origin = c2d::Origin::TopLeft;
        c2d::Color color = c2d::Color::Transparent;
        c2d::Color outlineColor = c2d::Color::Transparent;
        float outlineSize = 0;
        TweenType tweenType = Scale;
    };

    class CustomText {
    public:
        c2d::Color color = c2d::Color::White;
        int size = FONT_SIZE;
    };

    Skin(RetroIo *retroIo, const std::string &name);

    /// available skins names (built-in skins first, then user skins found in "RD/skins/")
    static std::vector<std::string> getList(RetroIo *retroIo);

    /// "my_skin" > "MY SKIN"
    static std::string getDisplayName(const std::string &name);

    std::string getName() const;

    CustomShape getShape(int groupId);

    CustomText getText(int groupId);

    c2d::Color getColor(ColorId id);

    /// full path of a skin image ("RD/skins/<name>/<file>" if it exists, romfs "skin/<file>" otherwise),
    /// or an empty string if image option is empty
    std::string getImagePath(int groupId, const std::string &option);

    int getInt(int groupId, const std::string &option);

    /// add a pulsing "glow" overlay to a shape (if enabled in skin effects)
    void addGlow(c2d::Shape *shape, const c2d::Vector2f &size, float cornersRadius);

private:
    c2d::config::Group addShape(const std::string &name, int id,
                                const c2d::FloatRect &rect, int corners_radius, const c2d::Origin &origin,
                                const c2d::Color &color, const c2d::Color &outlineColor, int outlineSize,
                                int tween_type);

    c2d::config::Group addText(const std::string &name, int id,
                               const c2d::Color &color, int size);

    void setShape(int id, const c2d::FloatRect &rect, int corners_radius,
                  const c2d::Color &color, const c2d::Color &outlineColor, int outlineSize);

    void setText(int id, const c2d::Color &color);

    void setColor(int groupId, int optionId, const c2d::Color &color);

    void applyNeon();

    RetroIo *io = nullptr;
    std::string m_name;
};

#endif //RETRODREAM_SKIN_H
