#ifndef WIDGETS_H
#define WIDGETS_H

#include <string>
#include <SFML/Graphics.hpp>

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

    void updateColor() {
        if (!enabled) {
            box.setFillColor(sf::Color(40, 44, 54));
            box.setOutlineColor(sf::Color(65, 70, 82));
            label.setFillColor(sf::Color(125, 132, 145));
            return;
        }
        label.setFillColor(sf::Color::White);
        switch (style) {
            case BTN_PRIMARY:
                box.setFillColor(hovered ? sf::Color(55, 130, 225) : sf::Color(38, 102, 185));
                box.setOutlineColor(sf::Color(110, 175, 250));
                break;
            case BTN_SUCCESS:
                box.setFillColor(hovered ? sf::Color(46, 160, 96) : sf::Color(34, 128, 76));
                box.setOutlineColor(sf::Color(90, 200, 135));
                break;
            case BTN_WARNING:
                box.setFillColor(hovered ? sf::Color(200, 135, 40) : sf::Color(168, 108, 28));
                box.setOutlineColor(sf::Color(235, 175, 80));
                break;
            case BTN_DANGER:
                box.setFillColor(hovered ? sf::Color(195, 65, 70) : sf::Color(158, 48, 52));
                box.setOutlineColor(sf::Color(230, 110, 115));
                break;
            case BTN_NEUTRAL:
            default:
                box.setFillColor(hovered ? sf::Color(68, 80, 105) : sf::Color(48, 58, 78));
                box.setOutlineColor(sf::Color(100, 116, 148));
                break;
        }
    }

    void centerLabel(float x, float y, float w, float h) {
        sf::FloatRect bounds = label.getLocalBounds();
        label.setPosition(x + (w - bounds.width) / 2.f - bounds.left,
                          y + (h - bounds.height) / 2.f - bounds.top);
    }

public:
    Button() : style(BTN_NEUTRAL), hovered(false), enabled(true) {}

    void setup(const std::string& text, const sf::Font& font, float x, float y, float w, float h,
               ButtonStyle btnStyle = BTN_NEUTRAL, unsigned fontSize = 14) {
        style = btnStyle;
        hovered = false;
        enabled = true;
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
        target.draw(box);
        target.draw(label);
    }
};

// A one-line text field with placeholder support. Click it to type, Backspace deletes.
class InputBox {
private:
    sf::RectangleShape box;
    sf::Text text;
    std::string value;
    std::string placeholder;
    bool focused;
    size_t maxLength;

    void updateLook() {
        box.setOutlineColor(focused ? sf::Color(110, 175, 255) : sf::Color(82, 92, 114));
        box.setFillColor(focused ? sf::Color(24, 30, 42) : sf::Color(18, 22, 30));
    }

public:
    InputBox() : focused(false), maxLength(20) {}

    void setup(const sf::Font& font, float x, float y, float w, float h, size_t maxChars,
               const std::string& hint = "") {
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

    const std::string& getText() const { return value; }
    void setText(const std::string& newText) { value = newText; }
    void setPlaceholder(const std::string& hint) { placeholder = hint; }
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

#endif
