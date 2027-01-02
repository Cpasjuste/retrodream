//
// Created by cpasjuste on 15/01/2020.
//

#include <algorithm>
#include <cmath>
#include "cross2d/c2d.h"
#include "cross2d/skeleton/sfml/Utf.hpp"
#include "main.h"
#include "letterbox.h"
#include "filer.h"
#include "utility.h"
#include "isoloader.h"
#include "borderlight.h"
#include "effects.h"
#include "flash/biosflash.h"
#include "flash/biosboot.h"
#include "flash/biosbackup.h"
#include "flash/block1partition.h"

using namespace c2d;

// selected title scrolling: delay before scrolling, delay when the end is reached (ms), speed (pixels per second)
#define SCROLL_DELAY 3000
#define SCROLL_END_DELAY 2000
#define SCROLL_SPEED 60
// layer drawn over the ui when a menu is opened: keep the list and the background visible
#define BLUR_ALPHA 120
// "paths" of the lists
#define PATH_FAVORITES "FAVORITES:"
#define PATH_RECENT "RECENT:"
// max number of recently played games
#define RECENT_MAX 20
// horizontal margin of the lines text
#define LINE_MARGIN 6

void ScrollText::setString(const std::string &string) {
    Text::setString(string);
    needBuild = true;
    scroll = 0;
}

// same layout as "Text", but not cut
void ScrollText::buildGlyphs() {
    needBuild = false;
    glyphs.clear();
    fullWidth = 0;

    Font *font = getFont();
    unsigned int size = getCharacterSize();
    Texture *texture = font ? font->getTexture(size) : nullptr;
    if (!texture) {
        return;
    }

    const float padding = 1;
    const float scale = (float) size / (float) C2D_DEFAULT_CHAR_SIZE;
    const auto texW = (float) texture->getTextureSize().x;
    const auto texH = (float) texture->getTextureSize().y;
    const float space = font->getGlyph(' ', size, false).advance;
    const float y = (float) size + font->getOffset().y * scale;
    float x = font->getOffset().x * scale;
    uint32_t prev = 0;

    const std::string &str = getString();
    auto it = str.begin();
    while (it < str.end()) {
        uint32_t c = 0;
        it = Utf<8>::decode(it, str.end(), c);
        x += font->getKerning(prev, c, size, false);
        prev = c;
        if (c == ' ') {
            x += space;
            continue;
        }

        const Glyph glyph = font->getGlyph(c, size, false);
        const float left = x + glyph.bounds.left - padding;
        const float right = x + glyph.bounds.left + glyph.bounds.width + padding;
        const float top = y + glyph.bounds.top - padding;
        const float bottom = y + glyph.bounds.top + glyph.bounds.height + padding;
        const float u1 = ((float) glyph.textureRect.left - padding) / texW;
        const float u2 = ((float) (glyph.textureRect.left + glyph.textureRect.width) + padding) / texW;
        const float v1 = ((float) glyph.textureRect.top - padding) / texH;
        const float v2 = ((float) (glyph.textureRect.top + glyph.textureRect.height) + padding) / texH;
        glyphs.push_back(Vertex({left, top}, Color::White, {u1, v1}));
        glyphs.push_back(Vertex({right, bottom}, Color::White, {u2, v2}));
        fullWidth = std::max(fullWidth, right);
        x += glyph.advance;
    }
}

float ScrollText::getFullWidth() {
    if (needBuild) {
        buildGlyphs();
    }
    return fullWidth;
}

void ScrollText::setScroll(int offset, float clipWidth) {
    if (offset == scroll) {
        return;
    }

    scroll = offset;
    if (scroll <= 0) {
        return;
    }

    if (needBuild) {
        buildGlyphs();
    }

    visible.clear();
    for (size_t i = 0; i + 1 < glyphs.size(); i += 2) {
        Vector2f p1 = glyphs[i].position, p2 = glyphs[i + 1].position;
        Vector2f t1 = glyphs[i].texCoords, t2 = glyphs[i + 1].texCoords;
        p1.x -= (float) scroll;
        p2.x -= (float) scroll;
        if (p2.x <= 0 || p1.x >= clipWidth || p2.x <= p1.x) {
            continue;
        }
        // cut the glyphs on the edges
        const float ratio = (t2.x - t1.x) / (p2.x - p1.x);
        if (p1.x < 0) {
            t1.x -= p1.x * ratio;
            p1.x = 0;
        }
        if (p2.x > clipWidth) {
            t2.x -= (p2.x - clipWidth) * ratio;
            p2.x = clipWidth;
        }
        const Color color = getFillColor();
        appendTextQuad(visible, Vertex({p1.x, p1.y}, color, {t1.x, t1.y}),
                       Vertex({p2.x, p1.y}, color, {t2.x, t1.y}),
                       Vertex({p1.x, p2.y}, color, {t1.x, t2.y}),
                       Vertex({p2.x, p2.y}, color, {t2.x, t2.y}));
    }
    visible.update();
}

void ScrollText::onDraw(Transform &transform, bool draw) {
    if (scroll <= 0) {
        Text::onDraw(transform, draw);
        return;
    }

    Texture *texture = getFont() ? getFont()->getTexture(getCharacterSize()) : nullptr;
    if (draw && texture) {
        Transform combined = transform * getTransform();
        c2d_renderer->draw(&visible, combined, texture);
    }
}

Line::Line(const FloatRect &rect, const std::string &str, Font *font, unsigned int fontSize) : RectangleShape(rect) {

    RectangleShape::setFillColor(Color::Transparent);

    text = new ScrollText(str, fontSize, font);
    text->setOrigin(Origin::Left);
    text->setPosition(LINE_MARGIN, rect.height / 2);
    text->setSizeMax(rect.width - ((float) fontSize) - 4, 0);
    RectangleShape::add(text);
}

void Line::setSize(const Vector2f &size) {
    Line::setSize(size.x, size.y);
}

void Line::setSize(float width, float height) {
    RectangleShape::setSize(width, height);
    text->setSizeMax(getSize().x - 8, 0);
}

void Line::setString(const std::string &string) {
    text->setString(string);
}

void Line::setColor(const Color &color) {
    text->setFillColor(color);
}

Text *Line::getText() {
    return text;
}

void Line::updateScroll(int time) {
    const float width = getSize().x - LINE_MARGIN * 2;
    const int distance = (int) std::ceil(text->getFullWidth() - width);
    if (time < SCROLL_DELAY || distance <= 0) {
        text->setScroll(0, width);
        return;
    }

    // wait, scroll to the end, wait, then start again
    const int duration = distance * 1000 / SCROLL_SPEED;
    time = (time - SCROLL_DELAY) % (duration + SCROLL_END_DELAY + SCROLL_DELAY);
    if (time < duration + SCROLL_END_DELAY) {
        text->setScroll(std::min(time * SCROLL_SPEED / 1000, distance), width);
    } else {
        text->setScroll(0, width);
    }
}

Filer::DirCache::DirCache(c2d::Io *io, const std::string &path, std::vector<c2d::Io::File> *files) {

    m_io = io;
    m_path = path + "/.cache";

    char *buffer = RetroUtility::readFile(m_io, m_path);
    if (!buffer) {
        return;
    }

    std::vector<std::string> items = Utility::split(buffer, "/");
    if (items.empty()) {
        free(buffer);
        return;
    }

    for (const auto &item : items) {
        std::vector<std::string> split = Utility::split(item, "\\");
        if (split.size() == 3) {
            // don't add dir cache if source doesn't exist anymore (cleanup cache)
            const std::string pathName = split[0];
            auto it = std::find_if(files->begin(), files->end(), [pathName](const Io::File &f) {
                return f.type == Io::Type::Directory && f.name == pathName;
            });
            if (it != files->end()) {
                // add
                m_dirList.push_back({split[0], split[1], split[2]});
            }
        }
    }

    free(buffer);
}

void Filer::DirCache::save() {

    std::string buffer = {};

    if (m_dirList.empty()) {
        return;
    }

    for (auto &item : m_dirList) {
        buffer += item.pathName + "\\";
        buffer += item.gameName + "\\";
        buffer += item.gameType + "/";
    }

    m_io->write(m_path, buffer.c_str(), buffer.size());
}

Filer::DirData *Filer::DirCache::getData(const std::string &pathName) {

    //printf("DirCache::getData(%s)\n", pathName.c_str());
    for (auto &ptr : m_dirList) {
        if (ptr.pathName == pathName) {
            return &ptr;
        }
    }

    return nullptr;
}

void Filer::DirCache::addData(const std::string &pathName, const std::string &gameName, const std::string &gameType) {
    m_dirList.push_back({pathName, gameName, gameType});
}

Filer::Filer(RetroDream *rd, Skin::CustomShape *shape)
        : SkinRect(shape) {

    retroDream = rd;
    io = (RetroIo *) retroDream->getRender()->getIo();

    // get lines text values
    skinFileText = RetroDream::getSkin()->getText(Skin::Id::FilerFileText);
    skinDirText = RetroDream::getSkin()->getText(Skin::Id::FilerDirText);
    int lineSpacing = RetroDream::getSkin()->getGroup(Skin::Id::FilerShape)->getOption(
            Skin::Id::FilerTextSpacing)->getInteger();
    int fontSize = skinFileText.size > skinDirText.size ? skinFileText.size : skinDirText.size;

    // calculate number of lines shown
    line_height = (float) (fontSize + lineSpacing);
    max_lines = (int) (shape->rect.height / line_height);
    if ((float) max_lines * line_height < shape->rect.height) {
        line_height = shape->rect.height / (float) max_lines;
    }

    // add selection rectangle (highlight)
    Skin::CustomShape shape2 = RetroDream::getSkin()->getShape(Skin::Id::FilerHighlightShape);
    highlight = new SkinRect(&shape2);
    RetroDream::getSkin()->addGlow(highlight, {shape2.rect.width, shape2.rect.height},
                                   (float) shape2.corners_radius);
    highlight->add(new BorderLight({shape2.rect.width, shape2.rect.height}, (float) shape2.corners_radius,
                                   {225, 250, 255}));
    SkinRect::add(highlight);

    // add lines
    for (unsigned int i = 0; i < (unsigned int) max_lines; i++) {
        FloatRect r = {0, (line_height * (float) i), shape->rect.width, line_height};
        auto line = new Line(r, "", retroDream->getRender()->getFont(), fontSize);
        line->setLayer(2);
        lines.push_back(line);
        SkinRect::add(line);
    }

    // "hide main rect" layer
    blurLayer = new RectangleShape({-shape->rect.left - 16, -shape->rect.top - 16,
                                    retroDream->getRender()->getSize().x + 64,
                                    retroDream->getRender()->getSize().y + 64});
    blurLayer->setFillColor(RetroDream::getSkin()->getColor(Skin::ColorBlur));
    blurLayer->setLayer(4);
    blurLayer->add(new TweenAlpha(0, BLUR_ALPHA, 0.3f));
    blurLayer->setVisibility(Visibility::Hidden);
    SkinRect::add(blurLayer);

    // over the lines, below the "hide main rect" layer
    letterBox = new LetterBox({shape->rect.width / 2, shape->rect.height / 2}, 132,
                              retroDream->getRender()->getFont());
    letterBox->setLayer(3);    // over the lines (setSelectionBack moves them to the end of their layer), behind the blur layer
    SkinRect::add(letterBox);

    favorites = new GameList(io, io->getSavePath() + "favorites.txt");
    recent = new GameList(io, io->getSavePath() + "recent.txt", RECENT_MAX);

    // previews timer delay
    previewImageDelay = RetroDream::getConfig()->getInt(RetroConfig::PreviewImageDelay);
    previewVideoDelay = RetroDream::getConfig()->getInt(RetroConfig::PreviewVideoDelay);
}

Filer::~Filer() {
    delete (favorites);
    delete (recent);
}

void Filer::setGame(RetroFile *file, const std::string &isoPath, const std::string &isoType) {
    file->isGame = true;
    file->isoPath = isoPath;
    file->isoType = isoType;
    file->isFavorite = favorites->contains(isoPath);
    // set medias path
    const std::string mediaPath = io->getDataPath() + "medias/";
    const std::string name = Utility::removeExt(isoPath.substr(isoPath.find_last_of('/') + 1));
    file->preview = mediaPath + RetroDream::getConfig()->get(RetroConfig::PreviewImagePath) + "/" + name + ".png";
    file->preview_video = mediaPath + RetroDream::getConfig()->get(RetroConfig::PreviewVideoPath) + "/" + name + ".roq";
}

void Filer::loadList() {
    RetroFile parent;
    parent.data = Io::File("..", "..", Io::Type::Directory, 0);
    parent.upperName = "..";
    files.push_back(parent);

    for (const auto &game: (list == Favorites ? favorites : recent)->getGames()) {
        // keep it in the list: it may be on a drive which is not connected
        if (!io->exist(game.isoPath)) {
            continue;
        }
        RetroFile file;
        file.data = Io::File(game.path.substr(game.path.find_last_of('/') + 1), game.path,
                             game.path == game.isoPath ? Io::Type::File : Io::Type::Directory, 0);
        file.upperName = Utility::toUpper(file.data.name);
        setGame(&file, game.isoPath, game.type);
        files.push_back(file);
    }

    if (list == Favorites) {
        std::sort(files.begin() + 1, files.end(), [](const RetroFile &a, const RetroFile &b) {
            return a.upperName < b.upperName;
        });
    }
}

void Filer::addLists() {
    // only where they are useful: at root, and with the games
    if (path != "/" && std::none_of(files.begin(), files.end(), [](const RetroFile &f) { return f.isGame; })) {
        return;
    }

    listsIndex = !files.empty() && files[0].data.name == ".." ? 1 : 0;
    for (List id: {Favorites, Recent}) {
        if ((id == Favorites ? favorites : recent)->getGames().empty()) {
            continue;
        }
        RetroFile file;
        file.list = id;
        file.upperName = id == Favorites ? "FAVORITES" : "RECENT";
        file.data = Io::File(file.upperName, id == Favorites ? PATH_FAVORITES : PATH_RECENT, Io::Type::Directory, 0);
        files.insert(files.begin() + listsIndex + listsCount, file);
        listsCount++;
    }
}

bool Filer::getDir(const std::string &p) {

    if (p.empty()) {
        return false;
    }

    //printf("getDir(%s):\n", p.c_str());

    letterBox->hide();
    files.clear();
    listsIndex = listsCount = 0;

    if (p == PATH_FAVORITES || p == PATH_RECENT) {
        if (list == None) {
            listParent = path;
        }
        list = p == PATH_FAVORITES ? Favorites : Recent;
        path = p;
        loadList();
        // on the first game
        setSelection(files.size() > 1 ? 1 : 0);
        previewClock.restart();
        return true;
    }

    list = None;
    path = p;
    if (path.size() > 1 && Utility::endsWith(path, "/")) {
        path = Utility::removeLastSlash(path);
    }

    // get directory listing
    std::vector<Io::File> dirList = io->getDirList(path, true, false);
#ifdef __DREAMCAST__
    if (path == "/") {
        // kos always registers these devices: hide "dev", and "cd" if there is no disc
        dirList.erase(std::remove_if(dirList.begin(), dirList.end(), [](const Io::File &file) {
            return file.name == "dev" || (file.name == "cd" && !GDPlay::isLoaded());
        }), dirList.end());
    }
#endif
    if (p != "/" && (dirList.empty() || dirList.at(0).name != "..")) {
        Io::File file("..", "..", Io::Type::Directory, 0);
        dirList.insert(dirList.begin(), file);
    }

    // get cached information about directories (for faster directory listing with lot of games)
    DirCache dirCache = DirCache(retroDream->getIo(), path, &dirList);

    for (auto const &fileData : dirList) {
        RetroFile file;
        file.data = fileData;
        file.upperName = Utility::toUpper(file.data.name);
        if (fileData.type == Io::Type::File) {
            if (RetroUtility::isGame(file.data.name)) {
                std::string type;
                if (Utility::endsWith(file.data.path, ".iso")) {
                    type = "ISO";
                } else if (Utility::endsWith(file.data.path, ".cdi")) {
                    type = "CDI";
                } else if (Utility::endsWith(file.data.path, ".gdi")) {
                    type = "GDI";
                } else if (Utility::endsWith(file.data.path, ".chd")) {
                    type = "CHD";
                }
                setGame(&file, file.data.path, type);
            }
        } else if (fileData.type == Io::Type::Directory) {
            DirData *dirData = dirCache.getData(fileData.name);
            if (dirData) {
                // dir cache found...
                //printf("getDirList: cached: %s\n", fileData.name.c_str());
                file.isGame = !dirData->gameType.empty();
                file.isoPath = file.isGame ? fileData.path + "/" + dirData->gameName : "";
                file.isoType = dirData->gameType;
            } else {
                // dir cache not found...
                //printf("getDirList: not cached: %s\n", fileData.name.c_str());
                std::vector<Io::File> gameFiles = io->findFiles(fileData.path, {".gdi", ".cdi", ".iso", ".chd"}, "track");
                Io::File gameFile = gameFiles.empty() ? Io::File() : gameFiles[0];
                // directory contains a game
                if (!gameFile.name.empty()) {
                    file.isGame = true;
                    // if sub dir contains iso, cdi or chd but more than one file, don't assume it's a game
                    if (Utility::endsWith(gameFile.name, ".cdi")) {
                        if (io->hasMoreThanOneFile(fileData.path)) {
                            file.isGame = false;
                        } else {
                            file.isoType = "CDI";
                        }
                    } else if (Utility::endsWith(gameFile.name, ".iso")) {
                        if (io->hasMoreThanOneFile(fileData.path)) {
                            file.isGame = false;
                        } else {
                            file.isoType = "ISO";
                        }
                    } else if (Utility::endsWith(gameFile.name, ".chd")) {
                        if (io->hasMoreThanOneFile(fileData.path)) {
                            file.isGame = false;
                        } else {
                            file.isoType = "CHD";
                        }
                    } else if (Utility::endsWith(gameFile.name, ".gdi")) {
                        file.isoType = "GDI";
                        if (io->exist(fileData.path + "/track01.iso")) {
                            file.isoType = "OPT";
                        }
                    }
                    if (file.isGame) {
                        file.isoPath = gameFile.path;
                    }
                }

                dirCache.addData(file.data.name, gameFile.name, file.isoType);
            }

            if (file.isGame) {
                setGame(&file, file.isoPath, file.isoType);
            }
        }

        files.push_back(file);
    }

    dirCache.save();
    addLists();
    setSelection(0);
    previewClock.restart();

    return true;
}

void Filer::refresh() {

    const std::string selected = getSelection().data.path;
    const int index = getIndex();
    getDir(path);
    if (!select(selected)) {
        setSelection(std::min(index, (int) files.size() - 1));
    }
}

bool Filer::select(const std::string &filePath) {
    for (size_t i = 0; i < files.size(); i++) {
        if (files[i].data.path == filePath) {
            setSelection((int) i);
            return true;
        }
    }
    return false;
}

void Filer::savePosition(bool save) {
    // the lists may be added or removed until the next start: don't count them
    std::string directory = path;
    int index = getIndex();
    if (list != None) {
        directory = listParent;
    } else if (index >= listsIndex + listsCount) {
        index -= listsCount;
    } else if (index > listsIndex) {
        index = listsIndex;
    }

    RetroConfig *config = RetroDream::getConfig();
    config->set(RetroConfig::FilerPath, directory, false);
    config->setInt(RetroConfig::FilerList, list, false);
    config->setInt(RetroConfig::FilerItem, index, save);
}

void Filer::restorePosition() {
    RetroConfig *config = RetroDream::getConfig();
    const int index = config->getInt(RetroConfig::FilerItem);
    const int id = config->getInt(RetroConfig::FilerList);

    getDir(config->get(RetroConfig::FilerPath));
    if (id == Favorites || id == Recent) {
        getDir(id == Favorites ? PATH_FAVORITES : PATH_RECENT);
        setSelection(index);
    } else {
        setSelection(index >= listsIndex ? index + listsCount : index);
    }
}

void Filer::toggleFavorite() {
    RetroFile *file = getSelectionPtr();
    if (!file || !file->isGame) {
        return;
    }

    const bool wasEmpty = favorites->getGames().empty();
    const std::string name = file->upperName;
    const bool add = !file->isFavorite;
    const bool saved = add ? favorites->add({file->isoType, file->data.path, file->isoPath})
                           : favorites->remove(file->isoPath);
    file->isFavorite = add;
    if (list == Favorites || (list == None && wasEmpty != favorites->getGames().empty())) {
        // the content of the list changed
        refresh();
    } else {
        updateLines();
    }

    if (saved) {
        retroDream->showSuccess(add ? "ADDED TO FAVORITES" : "REMOVED FROM FAVORITES", name);
    } else {
        retroDream->showStatus("FAVORITES", "COULD NOT SAVE THE FAVORITES");
    }
}

void Filer::removeRecent() {
    RetroFile *file = getSelectionPtr();
    if (list == Recent && file && file->isGame) {
        recent->remove(file->isoPath);
        refresh();
    }
}

void Filer::onDeleted(const std::string &p) {
    favorites->removePath(p);
    recent->removePath(p);
}

char Filer::getLetter(int index) const {
    const RetroFile &file = files.at(index);
    if (file.list != None || file.data.name == ".." || file.upperName.empty()) {
        return 0;
    }
    const char c = file.upperName[0];
    return c >= 'A' && c <= 'Z' ? c : '#';
}

void Filer::jump(int direction) {
    const int count = (int) files.size();
    int index = getIndex();
    if (index < 0 || index >= count) {
        return;
    }

    if (direction > 0) {
        const char letter = getLetter(index);
        while (index < count && getLetter(index) == letter) {
            index++;
        }
        if (index >= count) {
            // back to the first letter
            index = 0;
        }
        while (index < count - 1 && !getLetter(index)) {
            index++;
        }
    } else {
        // start of this letter, or of the previous one if we are already there
        index--;
        if (index < 0 || !getLetter(index)) {
            index = count - 1;
        }
        while (index > 0 && getLetter(index) && getLetter(index - 1) == getLetter(index)) {
            index--;
        }
    }

    if (getLetter(index)) {
        setSelection(index);
        letterBox->show(getLetter(index));
    }
}

void Filer::resetScroll() {
    scrollClock.restart();
    Line *line = getSelectionLine();
    if (line) {
        line->updateScroll(0);
    }
}

void Filer::updateLines() {

    scrollClock.restart();

    for (unsigned int i = 0; i < (unsigned int) max_lines; i++) {

        if (file_index + i >= files.size()) {
            lines[i]->setVisibility(Visibility::Hidden);
        } else {
            // set file
            const Filer::RetroFile &file = files[file_index + i];
            lines[i]->setVisibility(Visibility::Visible);
            lines[i]->setString(file.upperName);
            if (file.isFavorite || file.list != None) {
                lines[i]->getText()->setFillColor(RetroDream::getSkin()->getColor(Skin::ColorFavorite));
            } else {
                lines[i]->getText()->setFillColor(file.data.type == Io::Type::File ?
                                                  skinFileText.color : skinDirText.color);
            }
            // set highlight position and color
            if ((int) i == highlight_index) {
                // handle highlight
                highlightTarget = lines[i]->getPosition().y;
                if (!highlightMoved) {
                    highlightMoved = true;
                    highlight->setPosition(highlight->getPosition().x, highlightTarget);
                }
                // handle header title
                if (file.isGame) {
                    retroDream->getHeader()->setStringLeft(file.upperName);
                    retroDream->getHeader()->setStringRight(file.isoType);
                    if (file.isoType == "CDI" || file.isoType == "CHD") {
                        retroDream->getHeader()->setStringRightColor(RetroDream::getSkin()->getColor(Skin::ColorTypeCdi));
                    } else if (file.isoType == "GDI") {
                        retroDream->getHeader()->setStringRightColor(RetroDream::getSkin()->getColor(Skin::ColorTypeGdi));
                    } else if (file.isoType == "OPT") {
                        retroDream->getHeader()->setStringRightColor(RetroDream::getSkin()->getColor(Skin::ColorTypeOpt));
                    } else if (file.isoType == "ISO") {
                        retroDream->getHeader()->setStringRightColor(RetroDream::getSkin()->getColor(Skin::ColorTypeIso));
                    }
                    // help buttons
                    retroDream->getHelpBox()->setString(HelpBox::HelpButton::A, "RUN GAME");
                } else {
                    retroDream->getHeader()->setStringLeft(file.list != None ? file.upperName
                                                                             : Utility::toUpper(file.data.path));
                    retroDream->getHeader()->setStringRight(file.data.type == Io::Type::File ? "FIL" : "DIR");
                    retroDream->getHeader()->setStringRightColor(RetroDream::getSkin()->getColor(Skin::ColorTypeDir));
                    // help buttons
                    retroDream->getHelpBox()->setString(HelpBox::HelpButton::A,
                                                         file.list != None ? "OPEN LIST" : "ENTER DIRECTORY");
                }
            }
        }
    }

    if (files.empty()) {
        highlight->setVisibility(Visibility::Hidden, false);
    } else {
        highlight->setVisibility(Visibility::Visible, false);
    }
}

void Filer::enter() {

    const RetroFile file = getSelection();

    if (file.data.name == "..") {
        exit();
    } else if (file.list != None) {
        getDir(file.data.path);
    } else if (path == "/") {
        getDir(path + file.data.name);
    } else {
        getDir(path + "/" + file.data.name);
    }
}

void Filer::exit() {

    const std::string previous = path;
    if (list != None) {
        getDir(listParent);
        select(previous);
        return;
    }

    const size_t slash = path.find_last_of('/');
    if (path == "/" || slash == std::string::npos) {
        return;
    }

    // back on the directory we come from
    getDir(slash == 0 ? "/" : path.substr(0, slash));
    const std::string name = previous.substr(slash + 1);
    for (size_t i = 0; i < files.size(); i++) {
        if (files[i].list == None && files[i].data.name == name) {
            setSelection((int) i);
            break;
        }
    }
}

void Filer::up() {
    // from the first item to the last one
    setSelection(getIndex() > 0 ? getIndex() - 1 : (int) files.size() - 1);
}

void Filer::down() {
    // from the last item to the first one
    setSelection(getIndex() + 1 < (int) files.size() ? getIndex() + 1 : 0);
}

void Filer::page(int direction) {
    // stop on the first and last items
    const int last = (int) files.size() - 1;
    setSelection(std::max(0, std::min(getIndex() + direction * max_lines, last)));
}

void Filer::setSelection(int new_index) {

    const int count = (int) files.size();
    if (count > 0 && new_index >= count) {
        return;
    }

    // the selection stays in the middle, except at both ends of the list: no empty lines after the last item
    const int index = count > 0 ? std::max(0, new_index) : 0;
    file_index = std::max(0, std::min(index - max_lines / 2, count - max_lines));
    highlight_index = index - file_index;

    updateLines();
}

Filer::RetroFile Filer::getSelection() {

    if (!files.empty() && files.size() > (size_t) file_index + highlight_index) {
        return files.at(file_index + highlight_index);
    }

    return Filer::RetroFile();
}

Filer::RetroFile *Filer::getSelectionPtr() {

    if (!files.empty() && files.size() > (size_t) file_index + highlight_index) {
        return &files.at(file_index + highlight_index);
    }

    return nullptr;
}

Line *Filer::getSelectionLine() {

    if ((size_t) highlight_index < files.size()) {
        return lines.at(highlight_index);
    }

    return nullptr;
}

void Filer::setSelectionFront() {
    // a menu is opened: the list is not updated any more, the letter would stay there
    letterBox->hide();
    Line *line = getSelectionLine();
    if (line != nullptr) {
        highlight->setLayer(5);
        line->setLayer(6);
    }
}

void Filer::setSelectionBack() {
    Line *line = getSelectionLine();
    if (line != nullptr) {
        highlight->setLayer(1);
        // all of them: the selected line may have changed while the menu was opened
        for (auto &l : lines) {
            l->setLayer(2);
        }
    }
}

void Filer::setSize(const Vector2f &size) {
    Filer::setSize(size.x, size.y);
}

void Filer::setSize(float width, float height) {
    RectangleShape::setSize(width, height);
    highlight->setSize(width, highlight->getSize().y);
    for (auto &line : lines) {
        line->setSize(width, line->getSize().y);
    }
}

int Filer::getIndex() const {
    return file_index + highlight_index;
}

std::string Filer::getPath() const {
    return path;
}

void Filer::updateHighlight() {
    const float delta = std::min(highlightClock.restart().asSeconds(), 0.05f);
    const Vector2f position = highlight->getPosition();
    if (position.y == highlightTarget) {
        return;
    }

    float y = position.y + (highlightTarget - position.y) * (1 - std::exp(-delta * 24));
    if (std::fabs(highlightTarget - y) < 0.5f) {
        y = highlightTarget;
    }
    highlight->setPosition(position.x, y);
}

void Filer::onUpdate() {

    updateHighlight();

    // startup, attract mode...
    if (!retroDream->isUiReady()) {
        resetScroll();
        previewClock.restart();
        RectangleShape::onUpdate();
        return;
    }

    if (!isVisible()
        || retroDream->getOptionMenu()->isVisible()
        || retroDream->getFileMenu()->isVisible()
        || retroDream->getSystemMenu()->isVisible()
        || retroDream->getRegionFreeMenu()->isVisible()
        || retroDream->getScreenMenu()->isVisible()
        || retroDream->getCredits()->isVisible()
        || retroDream->getProgressBox()->isVisible()) {
        resetScroll();
        return;
    }

    Line *line = getSelectionLine();
    if (line) {
        line->updateScroll(scrollClock.getElapsedTime().asMilliseconds());
    }

    unsigned int keys = retroDream->getRender()->getInput()->getButtons();
    if (keys == 0) {
        Filer::RetroFile *file = getSelectionPtr();
        if (file && file->isGame) {
            if (previewClock.getElapsedTime().asMilliseconds() > previewImageDelay) {
                // load preview image
                if (!retroDream->getPreviewImage()->isLoaded()) {
                    retroDream->getPreviewImage()->load(file->preview);
                }
            }
            if (previewClock.getElapsedTime().asMilliseconds() > previewVideoDelay) {
                // load preview video
                if (!retroDream->getPreviewVideo()->isLoaded()) {
                    retroDream->getPreviewVideo()->load(file->preview_video);
                }
            }
        }
    }

    RectangleShape::onUpdate();
}

bool Filer::onInput(c2d::Input::Player *players) {

    if (retroDream->getOptionMenu()->isVisible()
        || retroDream->getFileMenu()->isVisible()
        || retroDream->getSystemMenu()->isVisible()
        || retroDream->getRegionFreeMenu()->isVisible()
        || retroDream->getScreenMenu()->isVisible()
        || retroDream->getCredits()->isVisible()
        || retroDream->getProgressBox()->isVisible()) {
        return false;
    }

    // stop previews in any case
    retroDream->getPreviewImage()->unload();
    retroDream->getPreviewVideo()->unload();
    previewClock.restart();
    resetScroll();

    unsigned int keys = players[0].buttons;
    if (keys & Input::Button::Up) {
        up();
    } else if (keys & Input::Button::Down) {
        down();
    } else if (keys & Input::Button::Right) {
        page(1);
    } else if (keys & Input::Button::Left) {
        page(-1);
    } else if ((keys & Input::Button::LT) && (keys & Input::Button::RT)) {
        // screenshot shortcut, see RetroDream::onInput
    } else if (keys & Input::Button::LT) {
        jump(-1);
    } else if (keys & Input::Button::RT) {
        jump(1);
    } else if (keys & Input::Button::A) {
        RetroFile file = getSelection();
        Io::Type type = file.data.type;
        if (file.isGame) {
            recent->add({file.isoType, file.data.path, file.isoPath});
            if (list == Recent) {
                // it's now the first one
                refresh();
            }
            // save last path
            savePosition();
            IsoLoader::run(retroDream, file.isoPath);
        } else if (type == Io::Type::Directory) {
            if (file.data.path == "/cd" && GDPlay::isGame()) {
                int ret = retroDream->getMessageBox()->show("RUN GDROM ?",
                                                            "DO YOU WANT TO RUN THIS GDROM OR BROWSE IT ?",
                                                            "RUN", "BROWSE");
                if (ret == MessageBox::RIGHT) {
                    enter();
                } else {
                    GDPlay::run(retroDream);
                }
            } else {
                enter();
            }
        } else if (BiosBackup::isBackup(file.data.name)) {
            // not a program
            retroDream->showStatus("BIOS BACKUP", "THIS FILE CAN'T BE LAUNCHED");
        } else if (RetroUtility::isElf(file.data.name)) {
            retroDream->warp();
            RetroUtility::exec(file.data.path);
            retroDream->unwarp();
        } else if (Utility::endsWith(file.data.name, ".bios", false)) {
            blurLayer->setVisibility(Visibility::Visible, true);
            flashBios(file);
            blurLayer->setVisibility(Visibility::Hidden, true);
        } else if (file.data.name == "system.rom" || file.data.name == "block1.rom") {
            blurLayer->setVisibility(Visibility::Visible, true);
            flashRom(file);
            blurLayer->setVisibility(Visibility::Hidden, true);
        } else if (Utility::endsWith(file.data.name, ".vmu", false)) {
            blurLayer->setVisibility(Visibility::Visible, true);
            restoreVmu(file);
            blurLayer->setVisibility(Visibility::Hidden, true);
        }
    } else if (keys & Input::Button::Y) {
        // not with a trigger (screenshot shortcut). The disc may have been removed since the last check
        const unsigned int held = retroDream->getRender()->getInput()->getHeldButtons();
        if (!(held & (Input::Button::LT | Input::Button::RT))) {
            const bool ready = GDPlay::check(retroDream);
            retroDream->getHelpBox()->setEnabled(HelpBox::HelpButton::Y, ready);
            if (ready) {
                GDPlay::run(retroDream);
            } else {
                retroDream->showStatus("GDROM", "NO GAME DISC IN THE DRIVE");
            }
        }
    } else if (keys & Input::Button::B) {
        exit();
    }

    return true;
}

void Filer::flashBios(const RetroFile &file) {

    int ret;

    // the console may not be able to start retrodream any more
    if (BiosBoot::isStock(file.data.path)) {
        ret = retroDream->getMessageBox()->show("ORIGINAL SEGA BIOS !",
                                                "WITHOUT A GD-ROM DRIVE, YOU WON'T BE ABLE TO "
                                                "START RETRODREAM OR FLASH A BIOS ANYMORE!",
                                                "CANCEL", "CONTINUE");
        if (ret != MessageBox::RIGHT) {
            return;
        }
    }

    ret = retroDream->getMessageBox()->show("BIOS FLASH",
                                                "YOU ARE ABOUT TO WRITE TO YOUR ROM CHIP. "
                                                "BE SURE YOU KNOW WHAT YOU'RE DOING!",
                                                "CANCEL", "CONFIRM");
    if (ret == MessageBox::RIGHT) {
        retroDream->getProgressBox()->setTitle("BIOS FLASHING IN PROGRESS");
        retroDream->getProgressBox()->setMessage(
                "DO NOT POWER OFF THE DREAMCAST OR DO ANYTHING STUPID...");
        retroDream->getProgressBox()->setProgress("LOADING STUFF.... \n", 0.0f);
        retroDream->getProgressBox()->setVisibility(Visibility::Visible);
        RetroDream *rd = retroDream;
        BiosFlash::flash(file.data.path, [rd](const std::string &msg, float progress) {
            if (progress < 0) {
                rd->getProgressBox()->setVisibility(Visibility::Hidden);
                rd->getMessageBox()->show("BIOS FLASH - ERROR", "\n" + msg, "OK");
                rd->getFiler()->getBlur()->setVisibility(Visibility::Hidden, true);
            } else if (progress > 1) {
                rd->getProgressBox()->setVisibility(Visibility::Hidden);
                rd->getMessageBox()->getTitleText()->setFillColor(RetroDream::getSkin()->getColor(Skin::ColorSuccess));
                rd->getMessageBox()->show("BIOS FLASH - SUCCESS", "\n" + msg, "OK");
                rd->getMessageBox()->getTitleText()->setFillColor(RetroDream::getSkin()->getColor(Skin::ColorError));
                rd->getFiler()->getBlur()->setVisibility(Visibility::Hidden, true);
            } else {
                rd->getProgressBox()->setProgress(msg, progress);
                rd->getRender()->flip(true, false);
            }
        });
    }
}

void Filer::flashRom(const RetroFile &file) {

    int ret = retroDream->getMessageBox()->show("ROM FLASH",
                                                "YOU ARE ABOUT TO WRITE TO YOUR FLASH ROM. "
                                                "BE SURE YOU KNOW WHAT YOU'RE DOING!",
                                                "CANCEL", "CONFIRM");
    if (ret == MessageBox::RIGHT) {

        // set partition
        Partition *partition;
        if (file.data.name == "system.rom") {
            partition = new SystemPartition();
        } else {
            partition = new Block1Partition();
        }

        if (!partition->read(io, file.data.path)) {
            retroDream->showStatus("FLASH ROM READ ERROR", partition->getErrorString());
            delete (partition);
            return;
        }

        if (!partition->write()) {
            retroDream->showStatus("FLASH ROM WRITE ERROR", partition->getErrorString());
            delete (partition);
            return;
        }

        delete (partition);
        retroDream->showSuccess("FLASH ROM", "FLASHROM BACKUP SUCCESSFULLY RESTORED");
    }
}

void Filer::restoreVmu(const Filer::RetroFile &file) {

    int ret = retroDream->getMessageBox()->show("VMU RESTORE",
                                                "YOU ARE ABOUT TO RESTORE TO YOUR SLOT ONE VMU.",
                                                "CANCEL", "CONFIRM");
    if (ret == MessageBox::RIGHT) {

        retroDream->getProgressBox()->setTitle("VMU RESTORE IN PROGRESS");
        retroDream->getProgressBox()->setMessage("\nDOING RAW VMU RESTORE...");
        retroDream->getProgressBox()->setProgress("PLEASE WAIT.... \n", 0.0f);
        retroDream->getProgressBox()->setVisibility(Visibility::Visible);

        RetroDream *rd = retroDream;
        RetroUtility::vmuRestore(
                file.data.path, [rd](const std::string &msg, float progress) {
                    if (progress < 0) {
                        rd->getProgressBox()->setVisibility(Visibility::Hidden);
                        rd->showStatus("VMU RESTORE ERROR", msg);
                    } else if (progress > 1) {
                        rd->getProgressBox()->setVisibility(Visibility::Hidden);
                        rd->showSuccess("VMU RESTORE SUCCESS", "VMU RESTORED FROM " + msg);
                    } else {
                        rd->getProgressBox()->setProgress(msg, progress);
                        rd->getRender()->flip(true, false);
                    }
                });
    }
}
