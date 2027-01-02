//
// Created by cpasjuste on 15/01/2020.
//

#ifndef RETRODREAM_FILER_H
#define RETRODREAM_FILER_H

#include "cross2d/skeleton/sfml/Text.hpp"
#include "skinrect.h"
#include "retroio.h"
#include "gamelist.h"

class RetroDream;

class LetterBox;

// text which can be scrolled horizontally, clipped to a width
class ScrollText : public c2d::Text {

public:

    ScrollText(const std::string &str, unsigned int fontSize, c2d::Font *font) : c2d::Text(str, fontSize, font) {}

    void setString(const std::string &string) override;

    // width of the whole text, even if it's cut by "setSizeMax"
    float getFullWidth();

    // offset in pixels, 0 to draw the text normally
    void setScroll(int offset, float clipWidth);

private:

    void onDraw(c2d::Transform &transform, bool draw = true) override;

    void buildGlyphs();

    // whole text (4 corners for each glyph), and its visible part
    std::vector<c2d::Vertex> glyphs;
    c2d::VertexArray visible{c2d::TextPrimitive};
    float fullWidth = 0;
    int scroll = 0;
    bool needBuild = true;
};

class Line : public c2d::RectangleShape {

public:

    Line(const c2d::FloatRect &rect, const std::string &str, c2d::Font *font, unsigned int fontSize);

    void setSize(const c2d::Vector2f &size) override;

    void setSize(float width, float height) override;

    void setString(const std::string &string);

    void setColor(const c2d::Color &color);

    c2d::Text *getText();

    // scroll the text if it's too long, "time" is the idle time in milliseconds
    void updateScroll(int time);

private:

    ScrollText *text = nullptr;
};

class Filer : public SkinRect {

public:

    class DirData {
    public:
        std::string pathName;
        std::string gameName;
        std::string gameType;
    };

    class DirCache {
    public:
        explicit DirCache(c2d::Io *io, const std::string &path, std::vector<c2d::Io::File> *files);

        DirData *getData(const std::string &pathName);

        void addData(const std::string &pathName, const std::string &gameName, const std::string &gameType);

        void save();

    private:
        c2d::Io *m_io = nullptr;
        std::string m_path;
        std::vector<DirData> m_dirList;
    };

    // lists of games, shown as directories
    enum List {
        None = 0,
        Favorites,
        Recent
    };

    class RetroFile {
    public:
        RetroFile() = default;

        c2d::Io::File data;
        std::string isoType;
        std::string isoPath;
        std::string preview;
        std::string preview_video;
        std::string upperName;
        bool isGame = false;
        bool isVmu = false;
        bool isFavorite = false;
        // not a file: opens a list
        List list = None;
    };

    enum FilerMode {
        Browse = 0,
        Game
    };

    Filer(RetroDream *retroDream, Skin::CustomShape *shape);

    ~Filer() override;

    // directory, or list (see getPath)
    bool getDir(const std::string &path);

    // reload the current directory, keep the selected file if it's still there
    void refresh();

    // current directory and selection, in the configuration
    void savePosition(bool save = true);

    void restorePosition();

    // opened list, or None for a directory
    List getList() const {
        return list;
    }

    // add or remove the selected game
    void toggleFavorite();

    void removeRecent();

    // to call when a file or directory was deleted
    void onDeleted(const std::string &path);

    // first game of the next (1) or previous (-1) letter
    void jump(int direction);

    RetroFile getSelection();

    RetroFile *getSelectionPtr();

    void setSelection(int index);

    void setSelectionFront();

    void setSelectionBack();

    Line *getSelectionLine();

    void up();

    void down();

    // previous (-1) or next (1) page
    void page(int direction);

    void enter();

    void exit();

    void setSize(const c2d::Vector2f &size) override;

    void setSize(float width, float height) override;

    int getIndex() const;

    // can be given to getDir, but it's not a real path if a list is opened
    std::string getPath() const;

    c2d::RectangleShape *getBlur() {
        return blurLayer;
    }

private:

    void updateLines();

    void loadList();

    // set the image and videos of a game
    void setGame(RetroFile *file, const std::string &isoPath, const std::string &isoType);

    // add the entries of the lists in the current directory
    void addLists();

    bool select(const std::string &filePath);

    char getLetter(int index) const;

    void resetScroll();

    void updateHighlight();

    void onUpdate() override;

    bool onInput(c2d::Input::Player *players) override;

    void flashBios(const RetroFile &file);

    void flashRom(const RetroFile &file);

    void restoreVmu(const RetroFile &file);

    std::string path;
    std::vector<RetroFile> files;
    std::vector<Line *> lines;
    GameList *favorites = nullptr;
    GameList *recent = nullptr;
    List list = None;
    // directory from which the list was opened
    std::string listParent;
    // entries of the lists in the current directory
    int listsIndex = 0;
    int listsCount = 0;
    LetterBox *letterBox = nullptr;
    Skin::CustomText skinFileText;
    Skin::CustomText skinDirText;
    RetroDream *retroDream = nullptr;
    RetroIo *io = nullptr;
    c2d::RectangleShape *highlight = nullptr;
    // the selection moves smoothly
    c2d::C2DClock highlightClock;
    float highlightTarget = 0;
    bool highlightMoved = false;
    c2d::RectangleShape *blurLayer = nullptr;
    c2d::C2DClock previewClock;
    // time since the last action, to scroll the selected title
    c2d::C2DClock scrollClock;
    float line_height;
    int max_lines;
    int file_index = 0;
    int highlight_index = 0;
    int previewImageDelay = 500;
    int previewVideoDelay = 5000;
};

#endif //RETRODREAM_FILER_H
