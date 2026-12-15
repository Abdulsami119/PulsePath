#ifndef WIDGETS_H
#define WIDGETS_H

#include <string>
#include <SFML/Graphics.hpp>
using namespace std;

enum ButtonStyle {
    BTN_NEUTRAL,
    BTN_PRIMARY,
    BTN_SUCCESS,
    BTN_WARNING,
    BTN_DANGER
};

// A clickable rectangle with a centred label and hover/disabled states
class Button {
private:
    sf::RectangleShape box;
    sf::Text label;
    ButtonStyle style;
    bool hovered;
    bool enabled;
    bool selected;

    void updateColor() {
        if (!enabled) {
            box.setFillColor(sf::Color(40, 44, 54));
            box.setOutlineColor(sf::Color(65, 70, 82));
            box.setOutlineThickness(1.f);
            label.setFillColor(sf::Color(125, 132, 145));
            return;
        }
        label.setFillColor(sf::Color::White);
        box.setOutlineThickness(selected ? 2.5f : 1.f);
        switch (style) {
            case BTN_PRIMARY:
                box.setFillColor(hovered ? sf::Color(56, 138, 238) : sf::Color(37, 108, 202));
                box.setOutlineColor(selected ? sf::Color::White : sf::Color(115, 182, 255));
                break;
            case BTN_SUCCESS:
                box.setFillColor(hovered ? sf::Color(42, 172, 106) : sf::Color(28, 138, 84));
                box.setOutlineColor(selected ? sf::Color::White : sf::Color(92, 214, 148));
                break;
            case BTN_WARNING:
                box.setFillColor(hovered ? sf::Color(218, 145, 38) : sf::Color(182, 114, 24));
                box.setOutlineColor(selected ? sf::Color::White : sf::Color(245, 188, 86));
                break;
            case BTN_DANGER:
                box.setFillColor(hovered ? sf::Color(212, 68, 76) : sf::Color(172, 46, 54));
                box.setOutlineColor(selected ? sf::Color::White : sf::Color(242, 116, 122));
                break;
            case BTN_NEUTRAL:
            default:
                box.setFillColor(hovered ? sf::Color(66, 80, 108) : sf::Color(44, 54, 74));
                box.setOutlineColor(selected ? sf::Color::White : sf::Color(94, 112, 145));
                break;
        }
    }

    void centerLabel(float x, float y, float w, float h) {
        sf::FloatRect bounds = label.getLocalBounds();
        label.setPosition(x + (w - bounds.width) / 2.f - bounds.left,
                          y + (h - bounds.height) / 2.f - bounds.top);
    }

public:
    Button() : style(BTN_NEUTRAL), hovered(false), enabled(true), selected(false) {}

    void setup(const string& text, const sf::Font& font, float x, float y, float w, float h,
               ButtonStyle btnStyle = BTN_NEUTRAL, unsigned fontSize = 14) {
        style = btnStyle;
        hovered = false;
        enabled = true;
        selected = false;
        box.setPosition(x, y);
        box.setSize(sf::Vector2f(w, h));
        box.setOutlineThickness(1.f);
        label.setFont(font);
        label.setString(text);
        label.setCharacterSize(fontSize);
        centerLabel(x, y, w, h);
        updateColor();
    }

    void setStyle(ButtonStyle btnStyle) {
        style = btnStyle;
        updateColor();
    }

    void setSelected(bool isSelected) {
        selected = isSelected;
        updateColor();
    }

    void setEnabled(bool isEnabled) {
        enabled = isEnabled;
        if (!enabled) {
            hovered = false;
        }
        updateColor();
    }

    bool isEnabled() const { return enabled; }

    bool contains(float x, float y) const {
        return enabled && box.getGlobalBounds().contains(x, y);
    }

    void updateHover(float x, float y) {
        if (!enabled) {
            hovered = false;
        } else {
            hovered = box.getGlobalBounds().contains(x, y);
        }
        updateColor();
    }

    void draw(sf::RenderTarget& target) const {
        sf::Vector2f pos = box.getPosition();
        sf::Vector2f sz = box.getSize();
        if (enabled) {
            sf::RectangleShape shadow(sz);
            shadow.setPosition(pos.x, pos.y + 2.f);
            shadow.setFillColor(sf::Color(0, 0, 0, 75));
            target.draw(shadow);
        }
        target.draw(box);
        if (enabled && sz.y >= 16.f) {
            sf::RectangleShape sheen(sf::Vector2f(sz.x - 2.f, 2.f));
            sheen.setPosition(pos.x + 1.f, pos.y + 1.f);
            sheen.setFillColor(sf::Color(255, 255, 255, hovered ? 38 : 20));
            target.draw(sheen);
        }
        target.draw(label);
    }
};

// A one-line text field with placeholder support. Click it to type, Backspace deletes.
class InputBox {
private:
    sf::RectangleShape box;
    sf::Text text;
    string value;
    string placeholder;
    bool focused;
    size_t maxLength;

    void updateLook() {
        box.setOutlineColor(focused ? sf::Color(110, 175, 255) : sf::Color(82, 92, 114));
        box.setFillColor(focused ? sf::Color(24, 30, 42) : sf::Color(18, 22, 30));
    }

public:
    InputBox() : focused(false), maxLength(20) {}

    void setup(const sf::Font& font, float x, float y, float w, float h, size_t maxChars,
               const string& hint = "") {
        box.setPosition(x, y);
        box.setSize(sf::Vector2f(w, h));
        box.setOutlineThickness(1.5f);
        text.setFont(font);
        text.setCharacterSize(15);
        text.setPosition(x + 9.f, y + (h - 19.f) / 2.f);
        maxLength = maxChars;
        placeholder = hint;
        updateLook();
    }

    void handleEvent(const sf::Event& event) {
        if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
            focused = box.getGlobalBounds().contains(static_cast<float>(event.mouseButton.x),
                                                     static_cast<float>(event.mouseButton.y));
            updateLook();
        } else if (focused && event.type == sf::Event::TextEntered) {
            if (event.text.unicode == 8) {
                if (!value.empty()) {
                    value.erase(value.size() - 1);
                }
            } else if (event.text.unicode == 127) {
                // Ctrl+Backspace on Windows clears the field quickly
                value.clear();
            } else if (event.text.unicode >= 32 && event.text.unicode < 127 && value.size() < maxLength) {
                value += static_cast<char>(event.text.unicode);
            }
        }
    }

    const string& getText() const { return value; }
    void setText(const string& newText) { value = newText; }
    void setPlaceholder(const string& hint) { placeholder = hint; }
    void clear() { value = ""; }
    bool isFocused() const { return focused; }
    void setFocused(bool newFocus) { focused = newFocus; updateLook(); }

    void draw(sf::RenderTarget& target) {
        if (value.empty() && !focused && !placeholder.empty()) {
            text.setFillColor(sf::Color(115, 125, 145));
            text.setString(placeholder);
        } else {
            text.setFillColor(sf::Color::White);
            text.setString(value + (focused ? "_" : ""));
        }
        target.draw(box);
        target.draw(text);
    }
};

// A clickable dropdown selector with scrollable item list
class Dropdown {
private:
    static const int MAX_ITEMS = 128;

    sf::RectangleShape box;
    sf::Text selectedText;
    sf::Text arrowText;
    const sf::Font* fontPtr;
    string items[MAX_ITEMS];
    int itemCount;
    int selectedIndex;
    int hoveredIndex;
    int scrollOffset;
    int maxVisible;
    float bx, by, bw, bh;
    float itemH;
    bool open;
    bool hovered;

    void clampScroll() {
        int maxScroll = itemCount - maxVisible;
        if (maxScroll < 0) maxScroll = 0;
        if (scrollOffset > maxScroll) scrollOffset = maxScroll;
        if (scrollOffset < 0) scrollOffset = 0;
    }

    void refreshLabel() {
        if (selectedIndex >= 0 && selectedIndex < itemCount) {
            selectedText.setString(items[selectedIndex]);
            selectedText.setFillColor(sf::Color::White);
        } else {
            selectedText.setString("Select location...");
            selectedText.setFillColor(sf::Color(125, 135, 155));
        }
        arrowText.setString(open ? "^" : "v");
        box.setOutlineColor((open || hovered) ? sf::Color(110, 175, 255) : sf::Color(82, 92, 114));
        box.setFillColor(open ? sf::Color(24, 30, 42) : sf::Color(18, 22, 30));
    }

public:
    Dropdown()
        : fontPtr(nullptr), itemCount(0), selectedIndex(-1), hoveredIndex(-1),
          scrollOffset(0), maxVisible(6), bx(0.f), by(0.f), bw(200.f), bh(32.f),
          itemH(26.f), open(false), hovered(false) {}

    void setup(const sf::Font& font, float x, float y, float w, float h, int maxVisibleItems = 6) {
        fontPtr = &font;
        bx = x;
        by = y;
        bw = w;
        bh = h;
        maxVisible = maxVisibleItems;
        open = false;
        hovered = false;
        hoveredIndex = -1;
        scrollOffset = 0;

        box.setPosition(x, y);
        box.setSize(sf::Vector2f(w, h));
        box.setOutlineThickness(1.5f);

        selectedText.setFont(font);
        selectedText.setCharacterSize(15);
        selectedText.setPosition(x + 9.f, y + (h - 19.f) / 2.f);

        arrowText.setFont(font);
        arrowText.setCharacterSize(13);
        arrowText.setFillColor(sf::Color(165, 195, 240));
        arrowText.setPosition(x + w - 20.f, y + (h - 16.f) / 2.f);

        refreshLabel();
    }

    void setItems(const string* list, int count, int defaultIdx = 0) {
        itemCount = (count > MAX_ITEMS) ? MAX_ITEMS : (count < 0 ? 0 : count);
        for (int i = 0; i < itemCount; i++) {
            items[i] = list[i];
        }
        if (itemCount == 0) {
            selectedIndex = -1;
        } else if (defaultIdx >= 0 && defaultIdx < itemCount) {
            selectedIndex = defaultIdx;
        } else {
            selectedIndex = 0;
        }
        scrollOffset = 0;
        open = false;
        hoveredIndex = -1;
        refreshLabel();
    }

    int getSelectedIndex() const { return selectedIndex; }
    void setSelectedIndex(int idx) {
        if (idx >= 0 && idx < itemCount) {
            selectedIndex = idx;
            refreshLabel();
        }
    }
    bool isOpen() const { return open; }
    void close() {
        open = false;
        hoveredIndex = -1;
        refreshLabel();
    }

    void updateHover(float mx, float my) {
        hovered = box.getGlobalBounds().contains(mx, my);
        hoveredIndex = -1;
        if (open && itemCount > 0) {
            int visible = (itemCount < maxVisible) ? itemCount : maxVisible;
            float listY = by + bh;
            if (mx >= bx && mx <= bx + bw && my >= listY && my <= listY + visible * itemH) {
                int row = static_cast<int>((my - listY) / itemH);
                int idx = scrollOffset + row;
                if (idx >= 0 && idx < itemCount) {
                    hoveredIndex = idx;
                }
            }
        }
        refreshLabel();
    }

    bool handleEvent(const sf::Event& event) {
        if (open && event.type == sf::Event::MouseWheelScrolled) {
            scrollOffset += (event.mouseWheelScroll.delta > 0) ? -1 : 1;
            clampScroll();
            return true;
        }
        if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
            float mx = static_cast<float>(event.mouseButton.x);
            float my = static_cast<float>(event.mouseButton.y);
            if (box.getGlobalBounds().contains(mx, my)) {
                open = !open;
                if (open && selectedIndex >= 0) {
                    scrollOffset = selectedIndex - maxVisible / 2;
                    clampScroll();
                }
                refreshLabel();
                return true;
            }
            if (open) {
                int visible = (itemCount < maxVisible) ? itemCount : maxVisible;
                float listY = by + bh;
                if (mx >= bx && mx <= bx + bw && my >= listY && my <= listY + visible * itemH) {
                    int row = static_cast<int>((my - listY) / itemH);
                    int idx = scrollOffset + row;
                    if (idx >= 0 && idx < itemCount) {
                        selectedIndex = idx;
                    }
                }
                open = false;
                hoveredIndex = -1;
                refreshLabel();
                return true;
            }
        }
        return false;
    }

    void drawBase(sf::RenderTarget& target) const {
        target.draw(box);
        target.draw(selectedText);
        target.draw(arrowText);
    }

    void drawList(sf::RenderTarget& target) const {
        if (!open || fontPtr == nullptr || itemCount <= 0) {
            return;
        }
        int visible = (itemCount < maxVisible) ? itemCount : maxVisible;
        float listY = by + bh;
        float listH = visible * itemH;

        sf::RectangleShape listBg(sf::Vector2f(bw, listH));
        listBg.setPosition(bx, listY);
        listBg.setFillColor(sf::Color(22, 27, 38));
        listBg.setOutlineThickness(1.5f);
        listBg.setOutlineColor(sf::Color(110, 175, 255));
        target.draw(listBg);

        for (int row = 0; row < visible; row++) {
            int idx = scrollOffset + row;
            if (idx >= itemCount) break;
            float ry = listY + row * itemH;

            if (idx == selectedIndex || idx == hoveredIndex) {
                sf::RectangleShape rowBg(sf::Vector2f(bw - 2.f, itemH));
                rowBg.setPosition(bx + 1.f, ry);
                rowBg.setFillColor(idx == selectedIndex ? sf::Color(44, 82, 138) : sf::Color(42, 52, 74));
                target.draw(rowBg);
            }

            sf::Text itemText(items[idx], *fontPtr, 14);
            itemText.setPosition(bx + 9.f, ry + 4.f);
            itemText.setFillColor(idx == selectedIndex ? sf::Color::White : sf::Color(220, 228, 242));
            target.draw(itemText);
        }

        // Scroll indicator bar if list is longer than visible window
        if (itemCount > visible) {
            float barX = bx + bw - 6.f;
            float thumbH = listH * (static_cast<float>(visible) / static_cast<float>(itemCount));
            if (thumbH < 16.f) thumbH = 16.f;
            int maxScroll = itemCount - visible;
            float ratio = (maxScroll > 0) ? (static_cast<float>(scrollOffset) / static_cast<float>(maxScroll)) : 0.f;
            float thumbY = listY + ratio * (listH - thumbH);

            sf::RectangleShape thumb(sf::Vector2f(4.f, thumbH));
            thumb.setPosition(barX, thumbY);
            thumb.setFillColor(sf::Color(110, 160, 230));
            target.draw(thumb);
        }
    }
};

#endif
