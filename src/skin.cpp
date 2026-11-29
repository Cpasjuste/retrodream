//
// Created by cpasjuste on 11/02/2021.
//

#include <algorithm>
#include "cross2d/c2d.h"
#include "colors.h"
#include "skin.h"

using namespace c2d;
using namespace c2d::config;

static std::string getSkinConfigPath(RetroIo *io, const std::string &name) {
    return io->getSkinsPath() + name + ".cfg";
}

Skin::Skin(RetroIo *retroIo, const std::string &name)
        : Config("SkinConfig", getSkinConfigPath(retroIo, name)), io(retroIo), m_name(name) {
    ///
    /// default skin values
    ///

    // background
    Group background = addShape("background", BackgroundShape,
                                FloatRect{6, 6, 628, 468},
                                8, Origin::TopLeft,
                                Color{97, 190, 236},
                                Color{49, 121, 159},
                                12, 0);
    // optional background image, drawn inside the background shape (0: linear filtering, 1: point filtering)
    background.addOption({"image", ""});
    background.addOption({"image_filter", 0});
    addGroup(background);

    // logo
    Group logo = addShape("logo", LogoShape,
                          FloatRect{388, 42, 230, 230},
                          0, Origin::TopLeft,
                          Color{255, 255, 255},
                          Color{255, 255, 255},
                          0, 0);
    logo.addOption({"image", "splash.png"});
    addGroup(logo);

    /// filer
    Group filer = addShape("filer", FilerShape,
                           FloatRect{9, 46, 370, 415},
                           8, Origin::TopLeft,
                           Color{204, 228, 240},
                           Color{49, 121, 159},
                           3, 0);
    // items text
    filer.addOption({"text_spacing", 8, FilerTextSpacing});
    filer.addGroup(addText("text_file", FilerFileText,
                           Color{97, 190, 236}, FONT_SIZE));
    filer.addGroup(addText("text_dir", FilerDirText,
                           Color{49, 121, 159}, FONT_SIZE));
    // highlight
    Group filerHighlight = addShape("highlight", FilerHighlightShape,
                                    FloatRect{1, 0, 368, 26},
                                    8, Origin::TopLeft,
                                    Color{240, 226, 107},
                                    Color{49, 121, 159},
                                    2, 0);
    filer.addGroup(filerHighlight);
    // filer_path
    Group filer_path = addShape("filer_path", FilerPathShape,
                                FloatRect{8, 8, 610, 30},
                                8, Origin::TopLeft,
                                Color{49, 121, 159},
                                Color{255, 255, 255},
                                2, 0);
    filer_path.addGroup(addText("text", FilerBarText,
                                Color{240, 226, 107}, FONT_SIZE));
    filer.addGroup(filer_path);
    //
    addGroup(filer);
    /// filer

    // preview image
    Group preview_image = addShape("preview_image", PreviewImageShape,
                                   FloatRect{505, 161, 228, 228},
                                   8, Origin::Center,
                                   Color{204, 228, 240},
                                   Color{49, 121, 159},
                                   4, 1);
    addGroup(preview_image);

    // preview video
    Group preview_video = addShape("preview_video", PreviewVideoShape,
                                   FloatRect{505, 375, 228, 171},
                                   8, Origin::Center,
                                   Color{204, 228, 240},
                                   Color{49, 121, 159},
                                   4, 1);
    addGroup(preview_video);

    // help box
    Group help = addShape("help", HelpShape,
                          FloatRect{508, 288, 233, 172},
                          8, Origin::Top,
                          Color{178, 226, 249},
                          Color{49, 121, 159},
                          3, 0);
    help.addOption({"buttons", "buttons.png"});
    addGroup(help);

    // menus
    Group menu = addShape("menu", MenuShape,
                          FloatRect{334, 46, 314, 282},
                          8, Origin::TopLeft,
                          Color{204, 228, 240},
                          Color{49, 121, 159},
                          3, 0);
    menu.addGroup(addText("text_left", MenuLeftText,
                          Color{49, 121, 159}, FONT_SIZE));
    menu.addGroup(addText("text_right", MenuRightText,
                          Color{255, 255, 255}, FONT_SIZE));
    // highlight
    Group menuHighlight = addShape("highlight", MenuHighlightShape,
                                   FloatRect{1, 0, 312, 26},
                                   8, Origin::TopLeft,
                                   Color{240, 226, 107},
                                   Color{49, 121, 159},
                                   2, 0);
    menu.addGroup(menuHighlight);
    addGroup(menu);

    // colors (titles, dialogs, status, game types...)
    Group colors("colors", Colors);
    colors.addOption({"title", COL_YELLOW, ColorTitle});
    colors.addOption({"title_outline", COL_BLUE_DARK, ColorTitleOutline});
    colors.addOption({"text_outline", Color::Black, ColorTextOutline});
    colors.addOption({"help_text", Color::White, ColorHelpText});
    colors.addOption({"debug_text", COL_BLUE_DARK, ColorDebugText});
    colors.addOption({"blur", Color::Gray, ColorBlur});
    colors.addOption({"success", COL_GREEN, ColorSuccess});
    colors.addOption({"error", COL_RED, ColorError});
    colors.addOption({"type_cdi", COL_YELLOW, ColorTypeCdi});
    colors.addOption({"type_gdi", COL_GREEN, ColorTypeGdi});
    colors.addOption({"type_opt", COL_GREEN_DARK, ColorTypeOpt});
    colors.addOption({"type_iso", COL_ORANGE, ColorTypeIso});
    colors.addOption({"type_dir", COL_BLUE_DARK, ColorTypeDir});
    colors.addOption({"dialog", COL_BLUE_LIGHT, ColorDialog});
    colors.addOption({"dialog_outline", COL_BLUE_DARK, ColorDialogOutline});
    colors.addOption({"dialog_text", COL_BLUE_DARK, ColorDialogText});
    colors.addOption({"dialog_title", COL_RED, ColorDialogTitle});
    colors.addOption({"button", COL_BLUE_DARK, ColorButton});
    colors.addOption({"button_outline", Color::White, ColorButtonOutline});
    colors.addOption({"button_selected_outline", COL_RED, ColorButtonSelectedOutline});
    colors.addOption({"credits", COL_BLUE_GRAY, ColorCredits});
    colors.addOption({"credits_outline", COL_BLUE_DARK, ColorCreditsOutline});
    colors.addOption({"credits_text", COL_BLUE_DARK, ColorCreditsText});
    colors.addOption({"credits_accent", COL_YELLOW, ColorCreditsAccent});
    addGroup(colors);

    // effects
    Group effects("effects", Effects);
    // pulsing overlay on highlights (transparent: disabled)
    effects.addOption({"glow_color", Color::Transparent, EffectGlowColor});
    effects.addOption({"glow_duration", 900, EffectGlowDuration});
    addGroup(effects);

    ///
    /// built-in skins defaults
    ///
    if (m_name == SKIN_NEON) {
        applyNeon();
    }

    ///
    /// load the configuration from file, overwriting default values
    ///
    io->create(io->getSkinsPath());
    if (!load() && m_name == SKIN_DEFAULT && io->exist(io->getLegacySkinPath())) {
        // migrate pre-skins "RD/skin.cfg" (may have been customized by the user)
        printf("Skin: migrating %s to %s\n", io->getLegacySkinPath().c_str(), getPath().c_str());
        load(io->getLegacySkinPath());
    }
    save();
}

///
/// "NEON": synthwave on dark translucent panels
///
void Skin::applyNeon() {
    const Color panel = {18, 8, 38, 215};
    const Color panelSolid = {22, 10, 44, 240};
    const Color cyan = {0, 232, 255};
    const Color magenta = {255, 46, 170};
    const Color yellow = {255, 214, 64};
    const Color lavender = {226, 214, 255};
    const Color violet = {150, 100, 255};

    // background: dark navy with a magenta neon frame, synthwave pixel art scene inside
    setShape(BackgroundShape, {6, 6, 628, 468}, 10, {10, 3, 26}, magenta, 6);
    getGroup(BackgroundShape)->getOption("image")->setString("neon_bg.png");
    getGroup(BackgroundShape)->getOption("image_filter")->setInteger(1);
    // logo: neon recolored logo (over the sun)
    setShape(LogoShape, {388, 42, 230, 230}, 0, Color::White, Color::White, 0);
    getGroup(LogoShape)->getOption("image")->setString("neon_logo.png");

    // filer
    setShape(FilerShape, {9, 46, 370, 415}, 10, panel, cyan, 2);
    setText(FilerFileText, {148, 232, 255});
    setText(FilerDirText, yellow);
    setShape(FilerHighlightShape, {1, 0, 368, 26}, 6, {255, 46, 170, 190}, {255, 160, 230}, 2);
    setShape(FilerPathShape, {8, 8, 610, 30}, 10, {34, 12, 66, 235}, magenta, 2);
    setText(FilerBarText, yellow);

    // previews
    setShape(PreviewImageShape, {505, 161, 228, 228}, 10, panel, magenta, 3);
    setShape(PreviewVideoShape, {505, 375, 228, 171}, 10, panel, magenta, 3);

    // help
    setShape(HelpShape, {508, 288, 233, 172}, 10, panel, cyan, 2);

    // menus
    setShape(MenuShape, {334, 46, 314, 282}, 10, panelSolid, magenta, 3);
    setText(MenuLeftText, cyan);
    setText(MenuRightText, lavender);
    setShape(MenuHighlightShape, {1, 0, 312, 26}, 6, {255, 46, 170, 190}, {255, 160, 230}, 2);

    // colors
    setColor(Colors, ColorTitle, yellow);
    setColor(Colors, ColorTitleOutline, {170, 20, 120});
    setColor(Colors, ColorTextOutline, {12, 2, 24});
    setColor(Colors, ColorHelpText, lavender);
    setColor(Colors, ColorDebugText, cyan);
    setColor(Colors, ColorBlur, {6, 2, 16});
    setColor(Colors, ColorSuccess, {57, 255, 140});
    setColor(Colors, ColorError, {255, 60, 100});
    setColor(Colors, ColorTypeCdi, yellow);
    setColor(Colors, ColorTypeGdi, {57, 255, 140});
    setColor(Colors, ColorTypeOpt, {0, 200, 170});
    setColor(Colors, ColorTypeIso, {255, 140, 40});
    setColor(Colors, ColorTypeDir, violet);
    setColor(Colors, ColorDialog, panelSolid);
    setColor(Colors, ColorDialogOutline, magenta);
    setColor(Colors, ColorDialogText, lavender);
    setColor(Colors, ColorDialogTitle, yellow);
    setColor(Colors, ColorButton, {44, 18, 86});
    setColor(Colors, ColorButtonOutline, violet);
    setColor(Colors, ColorButtonSelectedOutline, cyan);
    setColor(Colors, ColorCredits, panelSolid);
    setColor(Colors, ColorCreditsOutline, cyan);
    setColor(Colors, ColorCreditsText, lavender);
    setColor(Colors, ColorCreditsAccent, magenta);

    // effects: white shimmer on highlights
    setColor(Effects, EffectGlowColor, {255, 255, 255, 70});
}

std::vector<std::string> Skin::getList(RetroIo *retroIo) {
    std::vector<std::string> list = {SKIN_DEFAULT, SKIN_NEON};

    std::vector<Io::File> files = retroIo->getDirList(retroIo->getSkinsPath(), true, false);
    for (const auto &file: files) {
        if (file.type != Io::Type::File || !Utility::endsWith(file.name, ".cfg", false)) {
            continue;
        }
        std::string name = file.name.substr(0, file.name.size() - 4);
        if (!name.empty() && std::find(list.begin(), list.end(), name) == list.end()) {
            list.push_back(name);
        }
    }

    return list;
}

std::string Skin::getDisplayName(const std::string &name) {
    std::string display = Utility::toUpper(name);
    std::replace(display.begin(), display.end(), '_', ' ');
    return display;
}

std::string Skin::getName() const {
    return m_name;
}

config::Group Skin::addShape(const std::string &name, int id,
                             const c2d::FloatRect &rect, int corners_radius, const c2d::Origin &origin,
                             const c2d::Color &color, const c2d::Color &outlineColor, int outlineSize,
                             int tween_type) {
    config::Group group(name, id);
    group.addOption({"rect", rect});
    group.addOption({"corners_radius", corners_radius});
    group.addOption({"origin", (int) origin});
    group.addOption({"color", color});
    group.addOption({"outline_color", outlineColor});
    group.addOption({"outline_size", outlineSize});
    group.addOption({"tween_type", tween_type});
    return group;
}

void Skin::setShape(int id, const FloatRect &rect, int corners_radius,
                    const Color &color, const Color &outlineColor, int outlineSize) {
    Group *group = getGroup(id);
    if (!group) return;
    group->getOption("rect")->setFloatRect(rect);
    group->getOption("corners_radius")->setInteger(corners_radius);
    group->getOption("color")->setColor(color);
    group->getOption("outline_color")->setColor(outlineColor);
    group->getOption("outline_size")->setInteger(outlineSize);
}

Skin::CustomShape Skin::getShape(int groupId) {
    CustomShape shape;

    Group *group = getGroup(groupId);
    if (!group) {
        printf("Skin::getShape(%i): group not found...\n", groupId);
        return shape;
    }

    shape.rect = group->getOption("rect")->getFloatRect();
    shape.corners_radius = group->getOption("corners_radius")->getInteger();
    shape.origin = (Origin) group->getOption("origin")->getInteger();
    shape.color = group->getOption("color")->getColor();
    shape.outlineColor = group->getOption("outline_color")->getColor();
    shape.outlineSize = (float) group->getOption("outline_size")->getInteger();
    shape.tweenType = (TweenType) group->getOption("tween_type")->getInteger();

    return shape;
}

config::Group Skin::addText(const std::string &name, int id, const Color &color, int size) {
    config::Group group(name, id);
    group.addOption({"color", color});
    group.addOption({"size", size});
    return group;
}

void Skin::setText(int id, const Color &color) {
    Group *group = getGroup(id);
    if (!group) return;
    group->getOption("color")->setColor(color);
}

Skin::CustomText Skin::getText(int groupId) {
    CustomText customText;

    Group *group = getGroup(groupId);
    if (!group) {
        printf("Skin::getText(%i): group not found...\n", groupId);
        return customText;
    }

    customText.color = group->getOption("color")->getColor();
    customText.size = group->getOption("size")->getInteger();

    return customText;
}

void Skin::setColor(int groupId, int optionId, const Color &color) {
    Option *option = getOption(groupId, optionId);
    if (option) option->setColor(color);
}

Color Skin::getColor(ColorId id) {
    Option *option = getOption(Colors, id);
    if (!option) {
        printf("Skin::getColor(%i): option not found...\n", id);
        return Color::White;
    }
    return option->getColor();
}

std::string Skin::getImagePath(int groupId, const std::string &option) {
    Group *group = getGroup(groupId);
    Option *opt = group ? group->getOption(option) : nullptr;
    if (!opt || opt->getString().empty()) {
        return {};
    }

    std::string file = opt->getString();
    std::string path = io->getSkinsPath() + m_name + "/" + file;
    if (io->exist(path)) {
        return path;
    }

    return io->getRomFsPath() + "skin/" + file;
}

int Skin::getInt(int groupId, const std::string &option) {
    Group *group = getGroup(groupId);
    Option *opt = group ? group->getOption(option) : nullptr;
    return opt ? opt->getInteger() : 0;
}

void Skin::addGlow(c2d::Shape *shape, const c2d::Vector2f &size, float cornersRadius) {
    Option *colorOption = getOption(Effects, EffectGlowColor);
    Option *durationOption = getOption(Effects, EffectGlowDuration);
    if (!shape || !colorOption || colorOption->getColor().a == 0) {
        return;
    }

    Color to = colorOption->getColor();
    Color from = to;
    from.a = 0;
    float duration = (float) (durationOption ? durationOption->getInteger() : 900) / 1000.0f;

    // the overlay is a child of the highlight, so it follows its position/visibility,
    // and the (never ending) tween doesn't interfere with the highlight own tweens
    auto glow = new RectangleShape({0, 0, size.x, size.y});
    glow->setCornersRadius(cornersRadius);
    glow->setCornerPointCount(CORNER_POINTS);
    glow->setFillColor(from);
    glow->add(new TweenColor(from, to, duration, TweenLoop::PingPong, TweenState::Playing));
    shape->add(glow);
}
