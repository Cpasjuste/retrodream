//
// Created by cpasjuste on 11/02/2021.
//

#include <algorithm>
#include "cross2d/c2d.h"
#include "skin.h"

using namespace c2d;
using namespace c2d::config;

static std::string getSkinConfigPath(RetroIo *io, const std::string &name) {
    return io->getSkinsPath() + name + ".cfg";
}

Skin::Skin(RetroIo *retroIo, const std::string &name)
        : Config("SkinConfig", getSkinConfigPath(retroIo, name)), io(retroIo), m_name(name) {
    const Color panel = {18, 8, 38, 176};
    const Color panelPreview = {18, 8, 38, 215};
    const Color panelSolid = {22, 10, 44, 240};
    const Color highlight = {255, 46, 170, 190};
    const Color highlightOutline = {255, 160, 230};
    const Color cyan = {0, 232, 255};
    const Color magenta = {255, 46, 170};
    const Color yellow = {255, 214, 64};
    const Color green = {57, 255, 140};
    const Color lavender = {226, 214, 255};
    const Color violet = {150, 100, 255};

    ///
    /// default values ("NEON": synthwave on dark translucent panels)
    ///

    // background: dark navy with a magenta neon frame
    Group background = addShape("background", BackgroundShape,
                                FloatRect{6, 6, 628, 468},
                                10, Origin::TopLeft,
                                Color{10, 3, 26}, magenta,
                                6, 0);
    // optional background image, drawn inside the background shape (0: linear filtering, 1: point filtering)
    background.addOption({"image", ""});
    background.addOption({"image_filter", 0});
    // animated 3d scene, if there's no background image (0: disabled)
    background.addOption({"scene", 1});
    addGroup(background);

    // logo (over the sun)
    Group logo = addShape("logo", LogoShape,
                          FloatRect{388, 42, 230, 230},
                          0, Origin::TopLeft,
                          Color::White, Color::White,
                          0, 0);
    logo.addOption({"image", "neon_logo.png"});
    addGroup(logo);

    /// filer
    Group filer = addShape("filer", FilerShape,
                           FloatRect{9, 46, 370, 415},
                           10, Origin::TopLeft,
                           panel, cyan,
                           2, 0);
    // items text
    filer.addOption({"text_spacing", 8, FilerTextSpacing});
    filer.addGroup(addText("text_file", FilerFileText,
                           Color{148, 232, 255}, FONT_SIZE));
    filer.addGroup(addText("text_dir", FilerDirText,
                           yellow, FONT_SIZE));
    // highlight
    Group filerHighlight = addShape("highlight", FilerHighlightShape,
                                    FloatRect{1, 0, 368, 26},
                                    6, Origin::TopLeft,
                                    highlight, highlightOutline,
                                    2, 0);
    filer.addGroup(filerHighlight);
    // filer_path
    Group filer_path = addShape("filer_path", FilerPathShape,
                                FloatRect{8, 8, 610, 30},
                                10, Origin::TopLeft,
                                Color{34, 12, 66, 235}, magenta,
                                2, 0);
    filer_path.addGroup(addText("text", FilerBarText,
                                yellow, FONT_SIZE));
    filer.addGroup(filer_path);
    //
    addGroup(filer);
    /// filer

    // preview image
    Group preview_image = addShape("preview_image", PreviewImageShape,
                                   FloatRect{505, 161, 228, 228},
                                   10, Origin::Center,
                                   panelPreview, magenta,
                                   3, 1);
    addGroup(preview_image);

    // preview video
    Group preview_video = addShape("preview_video", PreviewVideoShape,
                                   FloatRect{505, 375, 228, 171},
                                   10, Origin::Center,
                                   panelPreview, magenta,
                                   3, 1);
    addGroup(preview_video);

    // help box
    Group help = addShape("help", HelpShape,
                          FloatRect{508, 288, 233, 172},
                          10, Origin::Top,
                          panel, cyan,
                          2, 0);
    help.addOption({"buttons", "buttons.png"});
    addGroup(help);

    // menus
    Group menu = addShape("menu", MenuShape,
                          FloatRect{334, 46, 314, 282},
                          10, Origin::TopLeft,
                          panelSolid, magenta,
                          3, 0);
    menu.addGroup(addText("text_left", MenuLeftText,
                          cyan, FONT_SIZE));
    menu.addGroup(addText("text_right", MenuRightText,
                          lavender, FONT_SIZE));
    // highlight
    Group menuHighlight = addShape("highlight", MenuHighlightShape,
                                   FloatRect{1, 0, 312, 26},
                                   6, Origin::TopLeft,
                                   highlight, highlightOutline,
                                   2, 0);
    menu.addGroup(menuHighlight);
    addGroup(menu);

    // colors (titles, dialogs, status, game types...)
    Group colors("colors", Colors);
    colors.addOption({"title", yellow, ColorTitle});
    colors.addOption({"title_outline", Color{170, 20, 120}, ColorTitleOutline});
    colors.addOption({"text_outline", Color{12, 2, 24}, ColorTextOutline});
    colors.addOption({"help_text", lavender, ColorHelpText});
    colors.addOption({"debug_text", cyan, ColorDebugText});
    colors.addOption({"blur", Color{6, 2, 16}, ColorBlur});
    colors.addOption({"success", green, ColorSuccess});
    colors.addOption({"error", Color{255, 60, 100}, ColorError});
    colors.addOption({"type_cdi", yellow, ColorTypeCdi});
    colors.addOption({"type_gdi", green, ColorTypeGdi});
    colors.addOption({"type_opt", Color{0, 200, 170}, ColorTypeOpt});
    colors.addOption({"type_iso", Color{255, 140, 40}, ColorTypeIso});
    colors.addOption({"type_dir", violet, ColorTypeDir});
    colors.addOption({"favorite", green, ColorFavorite});
    colors.addOption({"dialog", panelSolid, ColorDialog});
    colors.addOption({"dialog_outline", magenta, ColorDialogOutline});
    colors.addOption({"dialog_text", lavender, ColorDialogText});
    colors.addOption({"dialog_title", yellow, ColorDialogTitle});
    colors.addOption({"button", Color{44, 18, 86}, ColorButton});
    colors.addOption({"button_outline", violet, ColorButtonOutline});
    colors.addOption({"button_selected_outline", cyan, ColorButtonSelectedOutline});
    colors.addOption({"credits", panelSolid, ColorCredits});
    colors.addOption({"credits_outline", cyan, ColorCreditsOutline});
    colors.addOption({"credits_text", lavender, ColorCreditsText});
    colors.addOption({"credits_accent", magenta, ColorCreditsAccent});
    addGroup(colors);

    // effects
    Group effects("effects", Effects);
    // pulsing overlay on highlights (transparent: disabled)
    effects.addOption({"glow_color", Color{255, 255, 255, 70}, EffectGlowColor});
    effects.addOption({"glow_duration", 900, EffectGlowDuration});
    addGroup(effects);

    ///
    /// load the configuration from file, overwriting default values
    ///
    io->create(io->getSkinsPath());
    load();
    updateOldConfig();
    save();
}

// all values are saved in the configuration file: update the ones saved before the background was a 3d scene,
// if they were not customized
void Skin::updateOldConfig() {
    Option *image = getGroup(BackgroundShape)->getOption("image");
    if (image->getString() != "neon_bg.png" || io->exist(io->getSkinsPath() + m_name + "/neon_bg.png")) {
        return;
    }

    image->setString("");
    // more translucent panels
    for (int id: {FilerShape, HelpShape}) {
        Option *color = getGroup(id)->getOption("color");
        if (color->getColor() == Color(18, 8, 38, 215)) {
            color->setColor({18, 8, 38, 176});
        }
    }
}

std::vector<std::string> Skin::getList(RetroIo *retroIo) {
    std::vector<std::string> list = {SKIN_NEON};

    std::vector<Io::File> files = retroIo->getDirList(retroIo->getSkinsPath(), true, false);
    for (const auto &file: files) {
        if (file.type != Io::Type::File || !Utility::endsWith(file.name, ".cfg", false)) {
            continue;
        }
        std::string name = file.name.substr(0, file.name.size() - 4);
        // "default": old built-in skin, its file may still be there
        if (!name.empty() && name != "default" && std::find(list.begin(), list.end(), name) == list.end()) {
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
