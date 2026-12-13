#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <SFML/Graphics.hpp>
#include "System.h"
#include "FileHandler.h"
#include "Widgets.h"

static const int MAX_FIELDS = 5;
static const int MAX_LINES = 18;
static const int WAITING_VISIBLE = 5;
static const int PROGRESS_VISIBLE = 4;
static const int RESOURCE_VISIBLE = 6;
static const int HISTORY_PAGE_SIZE = 12;

enum StatusKind {
    STATUS_INFO,
    STATUS_OK,
    STATUS_WARN,
    STATUS_ERR
};

// ---------- Small helpers ----------

static std::string intToText(int number) {
    std::stringstream out;
    out << number;
    return out.str();
}

static std::string trimText(const std::string& text) {
    size_t start = 0;
    while (start < text.size() && (text[start] == ' ' || text[start] == '\t')) {
        start++;
    }
    size_t end = text.size();
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
        end--;
    }
    return text.substr(start, end - start);
}

static std::string fitText(const std::string& text, size_t maxChars) {
    if (text.size() <= maxChars) {
        return text;
    }
    if (maxChars <= 3) {
        return text.substr(0, maxChars);
    }
    return text.substr(0, maxChars - 3) + "...";
}

// Accepts an optional minus sign and 1 to 9 digits. Nothing else.
static bool parseWholeNumber(const std::string& text, int& value) {
    size_t start = 0;
    bool negative = false;
    if (!text.empty() && text[0] == '-') {
        negative = true;
        start = 1;
    }
    size_t digits = text.size() - start;
    if (digits == 0 || digits > 9) {
        return false;
    }
    int result = 0;
    for (size_t i = start; i < text.size(); i++) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        result = result * 10 + (text[i] - '0');
    }
    value = negative ? -result : result;
    return true;
}

static std::string nodeLabel(const System& sys, int node) {
    if (!sys.getGraph().isValidNode(node)) {
        return intToText(node);
    }
    return intToText(node) + " " + sys.getGraph().getNodeInfo(node).name;
}

static bool pointInRect(float px, float py, float x, float y, float w, float h) {
    return px >= x && px <= x + w && py >= y && py <= y + h;
}

// ---------- Map projection (auto-fits any node coordinates cleanly) ----------

struct MapTransform {
    float minX;
    float minY;
    float scale;
    float offsetX;
    float offsetY;
    bool valid;
};

static MapTransform computeMapTransform(const Graph& graph) {
    MapTransform t;
    t.minX = 0.f;
    t.minY = 0.f;
    t.scale = 1.f;
    t.offsetX = 427.f;
    t.offsetY = 355.f;
    t.valid = false;

    int count = graph.getNodeCount();
    if (count <= 0) {
        return t;
    }

    float minX = static_cast<float>(graph.getNodeInfo(0).x);
    float maxX = minX;
    float minY = static_cast<float>(graph.getNodeInfo(0).y);
    float maxY = minY;
    for (int i = 1; i < count; i++) {
        float x = static_cast<float>(graph.getNodeInfo(i).x);
        float y = static_cast<float>(graph.getNodeInfo(i).y);
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
    }

    // Target drawable area inside the map panel (leaves room for top banner and bottom legend)
    const float targetLeft = 56.f;
    const float targetTop = 122.f;
    const float targetW = 740.f;
    const float targetH = 478.f;

    float spanX = maxX - minX;
    float spanY = maxY - minY;
    float scaleX = (spanX > 0.f) ? (targetW / spanX) : 1.f;
    float scaleY = (spanY > 0.f) ? (targetH / spanY) : 1.f;
    float scale = (spanX > 0.f && spanY > 0.f) ? (scaleX < scaleY ? scaleX : scaleY)
                                                : (spanX > 0.f ? scaleX : scaleY);
    if (scale > 2.f) {
        scale = 2.f;
    }

    float usedW = spanX * scale;
    float usedH = spanY * scale;

    t.minX = minX;
    t.minY = minY;
    t.scale = scale;
    t.offsetX = targetLeft + (targetW - usedW) / 2.f;
    t.offsetY = targetTop + (targetH - usedH) / 2.f;
    t.valid = true;
    return t;
}

static sf::Vector2f nodeScreenPos(const Graph& graph, const MapTransform& t, int node) {
    if (!t.valid || !graph.isValidNode(node)) {
        return sf::Vector2f(427.f, 355.f);
    }
    const MapNode& info = graph.getNodeInfo(node);
    return sf::Vector2f(t.offsetX + (static_cast<float>(info.x) - t.minX) * t.scale,
                        t.offsetY + (static_cast<float>(info.y) - t.minY) * t.scale);
}

static float pointToSegmentDistSq(float px, float py, sf::Vector2f a, sf::Vector2f b) {
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float lenSq = dx * dx + dy * dy;
    if (lenSq <= 0.0001f) {
        float ex = px - a.x;
        float ey = py - a.y;
        return ex * ex + ey * ey;
    }
    float proj = ((px - a.x) * dx + (py - a.y) * dy) / lenSq;
    if (proj < 0.f) proj = 0.f;
    if (proj > 1.f) proj = 1.f;
    float cx = a.x + proj * dx;
    float cy = a.y + proj * dy;
    float ex = px - cx;
    float ey = py - cy;
    return ex * ex + ey * ey;
}

// ---------- Drawing helpers ----------

static void drawText(sf::RenderWindow& window, const sf::Font& font, const std::string& text,
                     float x, float y, unsigned size, sf::Color color) {
    sf::Text t(text, font, size);
    t.setPosition(x, y);
    t.setFillColor(color);
    window.draw(t);
}

static void drawCentered(sf::RenderWindow& window, const sf::Font& font, const std::string& text,
                         float cx, float cy, unsigned size, sf::Color color) {
    sf::Text t(text, font, size);
    sf::FloatRect b = t.getLocalBounds();
    t.setOrigin(b.left + b.width / 2.f, b.top + b.height / 2.f);
    t.setPosition(cx, cy);
    t.setFillColor(color);
    window.draw(t);
}

static void drawLine(sf::RenderWindow& window, sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color color) {
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float length = std::sqrt(dx * dx + dy * dy);
    sf::RectangleShape line(sf::Vector2f(length, thickness));
    line.setOrigin(0.f, thickness / 2.f);
    line.setPosition(a);
    line.setRotation(static_cast<float>(std::atan2(dy, dx) * 180.0 / 3.14159265358979));
    line.setFillColor(color);
    window.draw(line);
}

static void drawPanel(sf::RenderWindow& window, const sf::Font& font, const std::string& title,
                      float x, float y, float w, float h) {
    sf::RectangleShape panel(sf::Vector2f(w, h));
    panel.setPosition(x, y);
    panel.setFillColor(sf::Color(26, 31, 43));
    panel.setOutlineThickness(1.f);
    panel.setOutlineColor(sf::Color(64, 76, 98));
    window.draw(panel);

    sf::RectangleShape headerBar(sf::Vector2f(w, 28.f));
    headerBar.setPosition(x, y);
    headerBar.setFillColor(sf::Color(32, 39, 54));
    window.draw(headerBar);

    drawText(window, font, title, x + 10.f, y + 5.f, 15, sf::Color(165, 200, 255));
}

static sf::Color severityColor(int severity) {
    if (severity >= 5) return sf::Color(235, 82, 82);
    if (severity == 4) return sf::Color(240, 150, 55);
    if (severity == 3) return sf::Color(230, 205, 75);
    if (severity == 2) return sf::Color(115, 195, 235);
    return sf::Color(175, 190, 210);
}

static void drawPill(sf::RenderWindow& window, const sf::Font& font, const std::string& text,
                     float x, float y, float w, float h, sf::Color fill, sf::Color textColor) {
    sf::RectangleShape pill(sf::Vector2f(w, h));
    pill.setPosition(x, y);
    pill.setFillColor(fill);
    window.draw(pill);
    drawCentered(window, font, text, x + w / 2.f, y + h / 2.f - 1.f, 12, textColor);
}

static void drawRoute(sf::RenderWindow& window, const Graph& graph, const MapTransform& t,
                      const LinkedList<int>& route, sf::Color color) {
    for (ListNode<int>* current = route.getHead(); current != nullptr && current->next != nullptr;
         current = current->next) {
        if (graph.isValidNode(current->data) && graph.isValidNode(current->next->data)) {
            drawLine(window, nodeScreenPos(graph, t, current->data),
                     nodeScreenPos(graph, t, current->next->data), 6.f, color);
        }
    }
}

// ---------- UI State & Hit Tracking ----------

struct RowHit {
    int id;
    float x;
    float y;
    float w;
    float h;
};

struct AppState {
    System* sys;
    std::string folder;
    DispatchInfo route;
    bool hasRoute;
    bool dirty;
    bool shouldClose;

    int selectedCaseId;
    int selectedNode;
    int hoveredNode;
    int hoveredRoadA;
    int hoveredRoadB;

    int waitingScroll;
    int progressScroll;
    int ambulanceScroll;
    int hospitalScroll;
    int historyPage;

    std::string status;
    StatusKind statusKind;

    sf::Clock clickClock;
    int lastClickedCaseId;

    // Interactive sidebar hit targets rebuilt each frame
    RowHit waitingHits[WAITING_VISIBLE];
    int waitingHitCount;
    RowHit progressHits[PROGRESS_VISIBLE];
    int progressHitCount;
    RowHit ambulanceHits[RESOURCE_VISIBLE];
    int ambulanceHitCount;
    RowHit hospitalHits[RESOURCE_VISIBLE];
    int hospitalHitCount;

    // Interactive history dialog row hit targets
    RowHit historyHits[HISTORY_PAGE_SIZE];
    int historyHitCount;

    AppState()
        : sys(nullptr), folder("data"), hasRoute(false), dirty(false), shouldClose(false),
          selectedCaseId(NO_ID), selectedNode(-1), hoveredNode(-1), hoveredRoadA(-1), hoveredRoadB(-1),
          waitingScroll(0), progressScroll(0), ambulanceScroll(0), hospitalScroll(0), historyPage(0),
          statusKind(STATUS_INFO), lastClickedCaseId(NO_ID),
          waitingHitCount(0), progressHitCount(0), ambulanceHitCount(0), hospitalHitCount(0),
          historyHitCount(0) {}
};

static void setStatus(AppState& app, StatusKind kind, const std::string& msg) {
    app.statusKind = kind;
    app.status = msg;
}

static void selectCase(AppState& app, InputBox& caseIdBox, int caseId) {
    app.selectedCaseId = caseId;
    if (caseId == NO_ID) {
        caseIdBox.clear();
    } else {
        caseIdBox.setText(intToText(caseId));
    }
}

static void collectInProgressIds(const System& sys, LinkedList<int>& outIds) {
    outIds.clear();
    LinkedList<int> activeIds;
    sys.getActiveCaseIds(activeIds);
    for (ListNode<int>* cur = activeIds.getHead(); cur != nullptr; cur = cur->next) {
        const Emergency* e = sys.findEmergency(cur->data);
        if (e != nullptr && (e->status == DISPATCHED || e->status == DELIVERED)) {
            outIds.insertAtTail(e->id);
        }
    }
}

// ---------- Map drawing & hover ----------

static void updateMapHover(AppState& app, const MapTransform& t, float mx, float my) {
    app.hoveredNode = -1;
    app.hoveredRoadA = -1;
    app.hoveredRoadB = -1;

    if (!pointInRect(mx, my, 10.f, 58.f, 835.f, 584.f)) {
        return;
    }

    const Graph& graph = app.sys->getGraph();
    int nodeTotal = graph.getNodeCount();

    float bestNodeDistSq = 18.f * 18.f;
    for (int i = 0; i < nodeTotal; i++) {
        sf::Vector2f p = nodeScreenPos(graph, t, i);
        float dx = mx - p.x;
        float dy = my - p.y;
        float dSq = dx * dx + dy * dy;
        if (dSq <= bestNodeDistSq) {
            bestNodeDistSq = dSq;
            app.hoveredNode = i;
        }
    }
    if (app.hoveredNode != -1) {
        return;
    }

    float bestRoadDistSq = 8.f * 8.f;
    for (int i = 0; i < nodeTotal; i++) {
        sf::Vector2f a = nodeScreenPos(graph, t, i);
        for (ListNode<Road>* cur = graph.getRoadsFrom(i).getHead(); cur != nullptr; cur = cur->next) {
            int j = cur->data.to;
            if (j < i) {
                continue;
            }
            sf::Vector2f b = nodeScreenPos(graph, t, j);
            float dSq = pointToSegmentDistSq(mx, my, a, b);
            if (dSq <= bestRoadDistSq) {
                bestRoadDistSq = dSq;
                app.hoveredRoadA = i;
                app.hoveredRoadB = j;
            }
        }
    }
}

static void drawMap(sf::RenderWindow& window, const sf::Font& font, const AppState& app,
                    const MapTransform& t, Button& hideRouteBtn) {
    const System& sys = *app.sys;
    const Graph& graph = sys.getGraph();
    int nodeTotal = graph.getNodeCount();

    sf::RectangleShape frame(sf::Vector2f(835.f, 608.f));
    frame.setPosition(10.f, 58.f);
    frame.setFillColor(sf::Color(20, 24, 34));
    frame.setOutlineThickness(1.f);
    frame.setOutlineColor(sf::Color(64, 76, 98));
    window.draw(frame);

    // Subtle grid lines for spatial orientation
    for (float gx = 70.f; gx < 835.f; gx += 70.f) {
        sf::RectangleShape vline(sf::Vector2f(1.f, 584.f));
        vline.setPosition(10.f + gx, 58.f);
        vline.setFillColor(sf::Color(28, 33, 46));
        window.draw(vline);
    }
    for (float gy = 70.f; gy < 584.f; gy += 70.f) {
        sf::RectangleShape hline(sf::Vector2f(833.f, 1.f));
        hline.setPosition(11.f, 58.f + gy);
        hline.setFillColor(sf::Color(28, 33, 46));
        window.draw(hline);
    }

    // Road lines
    for (int i = 0; i < nodeTotal; i++) {
        for (ListNode<Road>* cur = graph.getRoadsFrom(i).getHead(); cur != nullptr; cur = cur->next) {
            const Road& road = cur->data;
            if (road.to < i) {
                continue;
            }
            bool isHovered = (app.hoveredRoadA == i && app.hoveredRoadB == road.to)
                             || (app.hoveredRoadA == road.to && app.hoveredRoadB == i);
            sf::Color color = road.isOpen
                              ? (isHovered ? sf::Color(175, 195, 225) : sf::Color(95, 108, 132))
                              : (isHovered ? sf::Color(255, 105, 105) : sf::Color(210, 58, 58));
            float thickness = isHovered ? 4.f : (road.isOpen ? 2.f : 3.f);
            drawLine(window, nodeScreenPos(graph, t, i), nodeScreenPos(graph, t, road.to), thickness, color);
        }
    }

    // Active dispatch route highlight
    if (app.hasRoute) {
        drawRoute(window, graph, t, app.route.routeToPatient, sf::Color(255, 150, 40));
        drawRoute(window, graph, t, app.route.routeToHospital, sf::Color(55, 210, 230));
    }

    // Road length labels (and closed [X] marker)
    for (int i = 0; i < nodeTotal; i++) {
        for (ListNode<Road>* cur = graph.getRoadsFrom(i).getHead(); cur != nullptr; cur = cur->next) {
            const Road& road = cur->data;
            if (road.to < i) {
                continue;
            }
            sf::Vector2f a = nodeScreenPos(graph, t, i);
            sf::Vector2f b = nodeScreenPos(graph, t, road.to);
            float mx = (a.x + b.x) / 2.f;
            float my = (a.y + b.y) / 2.f;
            std::string label = road.isOpen ? intToText(road.length) : ("X " + intToText(road.length));
            sf::RectangleShape bg(sf::Vector2f(road.isOpen ? 20.f : 32.f, 15.f));
            bg.setOrigin(bg.getSize().x / 2.f, bg.getSize().y / 2.f);
            bg.setPosition(mx, my);
            bg.setFillColor(sf::Color(20, 24, 34, 210));
            window.draw(bg);
            drawCentered(window, font, label, mx, my - 1.f, 11,
                         road.isOpen ? sf::Color(195, 205, 220) : sf::Color(255, 135, 135));
        }
    }

    // Highlight selected case's node if active
    int selectedCaseNode = -1;
    if (app.selectedCaseId != NO_ID) {
        const Emergency* sel = sys.findEmergency(app.selectedCaseId);
        if (sel != nullptr && sel->status != DISCHARGED && graph.isValidNode(sel->location)) {
            selectedCaseNode = sel->location;
        }
    }

    // Rings around nodes with Waiting or Dispatched patients
    LinkedList<int> caseIds;
    sys.getActiveCaseIds(caseIds);
    for (ListNode<int>* cur = caseIds.getHead(); cur != nullptr; cur = cur->next) {
        const Emergency* e = sys.findEmergency(cur->data);
        if (e == nullptr || !graph.isValidNode(e->location) || e->status == DELIVERED) {
            continue;
        }
        sf::CircleShape ring(e->status == WAITING ? 20.f : 23.f);
        ring.setOrigin(ring.getRadius(), ring.getRadius());
        ring.setPosition(nodeScreenPos(graph, t, e->location));
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineThickness(2.5f);
        ring.setOutlineColor(e->status == WAITING ? sf::Color(240, 215, 60) : sf::Color(255, 145, 45));
        window.draw(ring);
    }

    // Nodes
    for (int i = 0; i < nodeTotal; i++) {
        sf::Vector2f p = nodeScreenPos(graph, t, i);
        bool isSelected = (i == app.selectedNode || i == selectedCaseNode);
        bool isHovered = (i == app.hoveredNode);

        if (isSelected) {
            sf::CircleShape selRing(26.f);
            selRing.setOrigin(26.f, 26.f);
            selRing.setPosition(p);
            selRing.setFillColor(sf::Color(70, 170, 255, 35));
            selRing.setOutlineThickness(2.f);
            selRing.setOutlineColor(sf::Color(100, 200, 255));
            window.draw(selRing);
        }

        sf::CircleShape circle(14.f);
        circle.setOrigin(14.f, 14.f);
        circle.setPosition(p);
        circle.setFillColor(isHovered ? sf::Color(72, 128, 220) : sf::Color(46, 86, 155));
        circle.setOutlineThickness(isHovered ? 3.f : 2.f);
        circle.setOutlineColor(isHovered ? sf::Color::White : sf::Color(195, 210, 235));
        window.draw(circle);

        drawCentered(window, font, intToText(i), p.x, p.y - 1.f, 13, sf::Color::White);
        drawCentered(window, font, graph.getNodeInfo(i).name, p.x, p.y + 23.f, 11,
                     isSelected || isHovered ? sf::Color(235, 242, 255) : sf::Color(170, 182, 205));
    }

    // Hospital and ambulance markers stacked above nodes
    int* hospitalStack = new int[nodeTotal]();
    int* ambulanceStack = new int[nodeTotal]();

    LinkedList<int> hospitalIds;
    sys.getHospitalIds(hospitalIds);
    for (ListNode<int>* cur = hospitalIds.getHead(); cur != nullptr; cur = cur->next) {
        const Hospital* h = sys.findHospital(cur->data);
        if (h == nullptr || !graph.isValidNode(h->location)) {
            continue;
        }
        sf::Vector2f p = nodeScreenPos(graph, t, h->location);
        int level = hospitalStack[h->location]++;
        sf::RectangleShape marker(sf::Vector2f(30.f, 16.f));
        marker.setPosition(p.x + 4.f, p.y - 34.f - 18.f * level);
        marker.setFillColor(h->hasFreeBed() ? sf::Color(195, 52, 62) : sf::Color(105, 42, 48));
        marker.setOutlineThickness(1.f);
        marker.setOutlineColor(sf::Color::White);
        window.draw(marker);
        drawCentered(window, font, "H" + intToText(h->id), p.x + 19.f, p.y - 27.f - 18.f * level, 11, sf::Color::White);
    }

    LinkedList<int> ambulanceIds;
    sys.getAmbulanceIds(ambulanceIds);
    for (ListNode<int>* cur = ambulanceIds.getHead(); cur != nullptr; cur = cur->next) {
        const Ambulance* a = sys.findAmbulance(cur->data);
        if (a == nullptr || !graph.isValidNode(a->location)) {
            continue;
        }
        sf::Vector2f p = nodeScreenPos(graph, t, a->location);
        int level = ambulanceStack[a->location]++;
        sf::RectangleShape marker(sf::Vector2f(30.f, 16.f));
        marker.setPosition(p.x - 34.f, p.y - 34.f - 18.f * level);
        marker.setFillColor(a->isFree ? sf::Color(40, 152, 84) : sf::Color(210, 122, 34));
        marker.setOutlineThickness(1.f);
        marker.setOutlineColor(sf::Color::White);
        window.draw(marker);
        drawCentered(window, font, "A" + intToText(a->id), p.x - 19.f, p.y - 27.f - 18.f * level, 11, sf::Color::White);
    }

    delete[] hospitalStack;
    delete[] ambulanceStack;

    // Top-left map banner (route info or quick tip)
    sf::RectangleShape banner(sf::Vector2f(819.f, 28.f));
    banner.setPosition(18.f, 64.f);
    banner.setFillColor(sf::Color(16, 20, 29, 220));
    banner.setOutlineThickness(1.f);
    banner.setOutlineColor(app.hasRoute ? sf::Color(70, 160, 210) : sf::Color(50, 60, 80));
    window.draw(banner);

    if (app.hasRoute) {
        std::string info = "Route for Case #" + intToText(app.route.caseId)
                           + " | A" + intToText(app.route.ambulanceId) + " -> Patient (dist "
                           + intToText(app.route.ambulanceDistance) + ") -> H"
                           + intToText(app.route.hospitalId) + " (dist "
                           + intToText(app.route.hospitalDistance) + ")";
        drawText(window, font, info, 26.f, 69.f, 13, sf::Color(135, 225, 245));
        hideRouteBtn.draw(window);
    } else if (app.selectedNode >= 0 && graph.isValidNode(app.selectedNode)) {
        std::string tip = "Node " + nodeLabel(sys, app.selectedNode)
                          + " selected — click 'Add Case' to prefill location, or click any road to close/reopen.";
        drawText(window, font, tip, 26.f, 69.f, 13, sf::Color(160, 215, 255));
    } else {
        drawText(window, font,
                 "Tip: Click a case on the right to act on it, click a node to prefill location, or click a road to close/reopen.",
                 26.f, 69.f, 13, sf::Color(145, 158, 182));
    }

    // Compact legend bar along bottom of map frame
    sf::RectangleShape legendBg(sf::Vector2f(833.f, 24.f));
    legendBg.setPosition(11.f, 641.f);
    legendBg.setFillColor(sf::Color(28, 33, 46));
    window.draw(legendBg);

    float lx = 20.f;
    const float ly = 646.f;
    auto drawSwatch = [&](sf::Color c, const std::string& text) {
        sf::RectangleShape sw(sf::Vector2f(10.f, 10.f));
        sw.setPosition(lx, ly + 3.f);
        sw.setFillColor(c);
        window.draw(sw);
        drawText(window, font, text, lx + 14.f, ly, 12, sf::Color(195, 204, 220));
        lx += 14.f + static_cast<float>(text.size()) * 6.8f + 12.f;
    };
    drawSwatch(sf::Color(95, 108, 132), "Open");
    drawSwatch(sf::Color(210, 58, 58), "Closed");
    drawSwatch(sf::Color(240, 215, 60), "Waiting");
    drawSwatch(sf::Color(255, 145, 45), "Dispatched");
    drawSwatch(sf::Color(55, 210, 230), "To Hosp");
    drawSwatch(sf::Color(195, 52, 62), "H=Hosp");
    drawSwatch(sf::Color(40, 152, 84), "A=Free");
    drawSwatch(sf::Color(210, 122, 34), "A=Busy");
}

static void drawMapTooltip(sf::RenderWindow& window, const sf::Font& font, const AppState& app,
                           float mx, float my) {
    if (app.hoveredNode == -1 && app.hoveredRoadA == -1) {
        return;
    }
    const System& sys = *app.sys;
    const Graph& graph = sys.getGraph();
    std::string lines[6];
    int count = 0;

    if (app.hoveredNode != -1 && graph.isValidNode(app.hoveredNode)) {
        lines[count++] = "Node " + nodeLabel(sys, app.hoveredNode) + " (click to select)";

        // Hospitals at this node
        LinkedList<int> hIds;
        sys.getHospitalIds(hIds);
        for (ListNode<int>* cur = hIds.getHead(); cur != nullptr && count < 5; cur = cur->next) {
            const Hospital* h = sys.findHospital(cur->data);
            if (h != nullptr && h->location == app.hoveredNode) {
                lines[count++] = "Hospital H" + intToText(h->id) + ": "
                                 + intToText(h->availableBeds) + "/" + intToText(h->totalBeds) + " beds free";
            }
        }

        // Ambulances at this node
        LinkedList<int> aIds;
        sys.getAmbulanceIds(aIds);
        for (ListNode<int>* cur = aIds.getHead(); cur != nullptr && count < 5; cur = cur->next) {
            const Ambulance* a = sys.findAmbulance(cur->data);
            if (a != nullptr && a->location == app.hoveredNode) {
                lines[count++] = "Ambulance A" + intToText(a->id) + ": " + (a->isFree ? "Free" : "Busy");
            }
        }

        // Active cases at this node
        LinkedList<int> cIds;
        sys.getActiveCaseIds(cIds);
        for (ListNode<int>* cur = cIds.getHead(); cur != nullptr && count < 6; cur = cur->next) {
            const Emergency* e = sys.findEmergency(cur->data);
            if (e != nullptr && e->location == app.hoveredNode) {
                lines[count++] = "Case #" + intToText(e->id) + " " + e->patientName
                                 + " (S" + intToText(e->severity) + ", " + statusToString(e->status) + ")";
            }
        }
    } else if (app.hoveredRoadA != -1 && app.hoveredRoadB != -1) {
        int len = graph.getRoadLength(app.hoveredRoadA, app.hoveredRoadB);
        bool open = graph.isRoadOpen(app.hoveredRoadA, app.hoveredRoadB);
        lines[count++] = "Road " + intToText(app.hoveredRoadA) + " - " + intToText(app.hoveredRoadB)
                         + " (length " + intToText(len) + ")";
        lines[count++] = std::string("Status: ") + (open ? "Open" : "Closed") + "  |  Click to "
                         + (open ? "close" : "reopen");
    }

    if (count == 0) {
        return;
    }

    float maxW = 0.f;
    for (int i = 0; i < count; i++) {
        sf::Text measure(lines[i], font, 12);
        float w = measure.getLocalBounds().width;
        if (w > maxW) maxW = w;
    }
    float boxW = maxW + 18.f;
    float boxH = 12.f + count * 17.f;
    float tx = mx + 14.f;
    float ty = my + 14.f;
    if (tx + boxW > 842.f) tx = mx - boxW - 10.f;
    if (ty + boxH > 638.f) ty = my - boxH - 10.f;
    if (tx < 12.f) tx = 12.f;
    if (ty < 60.f) ty = 60.f;

    sf::RectangleShape tip(sf::Vector2f(boxW, boxH));
    tip.setPosition(tx, ty);
    tip.setFillColor(sf::Color(15, 18, 26, 240));
    tip.setOutlineThickness(1.f);
    tip.setOutlineColor(sf::Color(110, 155, 225));
    window.draw(tip);

    for (int i = 0; i < count; i++) {
        drawText(window, font, lines[i], tx + 9.f, ty + 6.f + i * 17.f, 12,
                 i == 0 ? sf::Color(175, 215, 255) : sf::Color(225, 230, 240));
    }
}

// ---------- Right sidebar panels ----------

struct SidebarWidgets {
    Button waitUp, waitDown;
    Button progUp, progDown;
    Button ambUp, ambDown;
    Button hospUp, hospDown;

    Button selDetails, selEdit, selCancel, selDeliver, selDischarge;
};

static void clampScroll(int& scroll, int total, int visible) {
    int maxScroll = total - visible;
    if (maxScroll < 0) maxScroll = 0;
    if (scroll > maxScroll) scroll = maxScroll;
    if (scroll < 0) scroll = 0;
}

static void drawWaitingPanel(sf::RenderWindow& window, const sf::Font& font, AppState& app,
                             SidebarWidgets& sb, float mx, float my) {
    const float x = 853.f;
    const float y = 58.f;
    const float w = 417.f;
    const float h = 176.f;

    LinkedList<int> ids;
    app.sys->getWaitingOrder(ids);
    clampScroll(app.waitingScroll, ids.size(), WAITING_VISIBLE);

    drawPanel(window, font, "Waiting Queue (" + intToText(ids.size()) + ")", x, y, w, h);

    bool showScroll = ids.size() > WAITING_VISIBLE;
    sb.waitUp.setEnabled(app.waitingScroll > 0);
    sb.waitDown.setEnabled(app.waitingScroll + WAITING_VISIBLE < ids.size());
    if (showScroll) {
        sb.waitUp.draw(window);
        sb.waitDown.draw(window);
    }

    app.waitingHitCount = 0;
    if (ids.isEmpty()) {
        drawText(window, font, "No waiting emergencies.", x + 12.f, y + 40.f, 14, sf::Color(150, 162, 185));
        return;
    }

    int idx = 0;
    int shown = 0;
    for (ListNode<int>* cur = ids.getHead(); cur != nullptr; cur = cur->next) {
        if (idx < app.waitingScroll) {
            idx++;
            continue;
        }
        if (shown >= WAITING_VISIBLE) {
            break;
        }
        const Emergency* e = app.sys->findEmergency(cur->data);
        if (e != nullptr) {
            float rx = x + 6.f;
            float ry = y + 34.f + shown * 27.f;
            float rw = w - 12.f;
            float rh = 24.f;

            bool isSelected = (e->id == app.selectedCaseId);
            bool isHovered = pointInRect(mx, my, rx, ry, rw, rh);

            sf::RectangleShape rowBg(sf::Vector2f(rw, rh));
            rowBg.setPosition(rx, ry);
            rowBg.setFillColor(isSelected ? sf::Color(46, 78, 128)
                                          : (isHovered ? sf::Color(38, 46, 64) : sf::Color(30, 36, 50)));
            rowBg.setOutlineThickness(isSelected ? 1.5f : 0.f);
            rowBg.setOutlineColor(sf::Color(110, 180, 255));
            window.draw(rowBg);

            drawText(window, font, intToText(idx + 1) + ".", rx + 6.f, ry + 4.f, 13, sf::Color(150, 165, 190));
            drawText(window, font, "#" + intToText(e->id), rx + 30.f, ry + 4.f, 13, sf::Color::White);
            drawPill(window, font, "S" + intToText(e->severity), rx + 82.f, ry + 3.f, 26.f, 18.f,
                     severityColor(e->severity), sf::Color(18, 22, 30));
            drawText(window, font, fitText(e->patientName, 12), rx + 116.f, ry + 4.f, 13, sf::Color(235, 240, 250));
            drawText(window, font, "@ " + fitText(nodeLabel(*app.sys, e->location), 18),
                     rx + 228.f, ry + 4.f, 13, sf::Color(175, 190, 215));

            RowHit& hit = app.waitingHits[app.waitingHitCount++];
            hit.id = e->id;
            hit.x = rx;
            hit.y = ry;
            hit.w = rw;
            hit.h = rh;
        }
        idx++;
        shown++;
    }
}

static void drawInProgressPanel(sf::RenderWindow& window, const sf::Font& font, AppState& app,
                                SidebarWidgets& sb, float mx, float my) {
    const float x = 853.f;
    const float y = 240.f;
    const float w = 417.f;
    const float h = 148.f;

    LinkedList<int> ids;
    collectInProgressIds(*app.sys, ids);
    clampScroll(app.progressScroll, ids.size(), PROGRESS_VISIBLE);

    drawPanel(window, font, "In Progress: Dispatched / Delivered (" + intToText(ids.size()) + ")", x, y, w, h);

    bool showScroll = ids.size() > PROGRESS_VISIBLE;
    sb.progUp.setEnabled(app.progressScroll > 0);
    sb.progDown.setEnabled(app.progressScroll + PROGRESS_VISIBLE < ids.size());
    if (showScroll) {
        sb.progUp.draw(window);
        sb.progDown.draw(window);
    }

    app.progressHitCount = 0;
    if (ids.isEmpty()) {
        drawText(window, font, "No cases currently dispatched or delivered.", x + 12.f, y + 40.f, 14,
                 sf::Color(150, 162, 185));
        return;
    }

    int idx = 0;
    int shown = 0;
    for (ListNode<int>* cur = ids.getHead(); cur != nullptr; cur = cur->next) {
        if (idx < app.progressScroll) {
            idx++;
            continue;
        }
        if (shown >= PROGRESS_VISIBLE) {
            break;
        }
        const Emergency* e = app.sys->findEmergency(cur->data);
        if (e != nullptr) {
            float rx = x + 6.f;
            float ry = y + 34.f + shown * 27.f;
            float rw = w - 12.f;
            float rh = 24.f;

            bool isSelected = (e->id == app.selectedCaseId);
            bool isHovered = pointInRect(mx, my, rx, ry, rw, rh);

            sf::RectangleShape rowBg(sf::Vector2f(rw, rh));
            rowBg.setPosition(rx, ry);
            rowBg.setFillColor(isSelected ? sf::Color(46, 78, 128)
                                          : (isHovered ? sf::Color(38, 46, 64) : sf::Color(30, 36, 50)));
            rowBg.setOutlineThickness(isSelected ? 1.5f : 0.f);
            rowBg.setOutlineColor(sf::Color(110, 180, 255));
            window.draw(rowBg);

            bool disp = (e->status == DISPATCHED);
            drawText(window, font, "#" + intToText(e->id), rx + 8.f, ry + 4.f, 13, sf::Color::White);
            drawText(window, font, fitText(e->patientName, 12), rx + 62.f, ry + 4.f, 13, sf::Color(235, 240, 250));
            drawPill(window, font, disp ? "Dispatched" : "Delivered", rx + 178.f, ry + 3.f, 84.f, 18.f,
                     disp ? sf::Color(210, 122, 34) : sf::Color(42, 158, 180), sf::Color::White);
            drawText(window, font, "A" + intToText(e->ambulanceId) + " -> H" + intToText(e->hospitalId),
                     rx + 274.f, ry + 4.f, 13, sf::Color(185, 200, 222));

            RowHit& hit = app.progressHits[app.progressHitCount++];
            hit.id = e->id;
            hit.x = rx;
            hit.y = ry;
            hit.w = rw;
            hit.h = rh;
        }
        idx++;
        shown++;
    }
}

static void drawSelectedPanel(sf::RenderWindow& window, const sf::Font& font, const AppState& app,
                              SidebarWidgets& sb) {
    const float x = 853.f;
    const float y = 394.f;
    const float w = 417.f;
    const float h = 86.f;

    const Emergency* sel = (app.selectedCaseId != NO_ID) ? app.sys->findEmergency(app.selectedCaseId) : nullptr;
    std::string title = sel != nullptr ? ("Selected Case: #" + intToText(sel->id)) : "Selected Case";
    drawPanel(window, font, title, x, y, w, h);

    if (sel == nullptr) {
        drawText(window, font, "Click any case row above (or enter an ID & Search) to act on it.",
                 x + 12.f, y + 40.f, 13, sf::Color(150, 162, 185));
        return;
    }

    std::string summary = fitText(sel->patientName, 13) + "  |  " + fitText(sel->emergencyType, 14)
                          + "  |  Sev " + intToText(sel->severity)
                          + "  |  " + statusToString(sel->status);
    drawText(window, font, summary, x + 12.f, y + 32.f, 13, sf::Color(235, 240, 250));

    sb.selDetails.draw(window);
    if (sel->status == WAITING) {
        sb.selEdit.draw(window);
        sb.selCancel.draw(window);
    } else if (sel->status == DISPATCHED) {
        sb.selDeliver.draw(window);
    } else if (sel->status == DELIVERED) {
        sb.selDischarge.draw(window);
    } else {
        drawText(window, font, "Archived in AVL History", x + 115.f, y + 56.f, 13, sf::Color(155, 195, 165));
    }
}

static void drawResourcePanels(sf::RenderWindow& window, const sf::Font& font, AppState& app,
                               SidebarWidgets& sb, float mx, float my) {
    // Ambulances (left)
    const float ax = 853.f;
    const float ay = 486.f;
    const float aw = 205.f;
    const float ah = 180.f;

    LinkedList<int> aIds;
    app.sys->getAmbulanceIds(aIds);
    clampScroll(app.ambulanceScroll, aIds.size(), RESOURCE_VISIBLE);
    drawPanel(window, font, "Ambulances (" + intToText(aIds.size()) + ")", ax, ay, aw, ah);

    sb.ambUp.setEnabled(app.ambulanceScroll > 0);
    sb.ambDown.setEnabled(app.ambulanceScroll + RESOURCE_VISIBLE < aIds.size());
    if (aIds.size() > RESOURCE_VISIBLE) {
        sb.ambUp.draw(window);
        sb.ambDown.draw(window);
    }

    app.ambulanceHitCount = 0;
    int idx = 0;
    int shown = 0;
    for (ListNode<int>* cur = aIds.getHead(); cur != nullptr; cur = cur->next) {
        if (idx < app.ambulanceScroll) {
            idx++;
            continue;
        }
        if (shown >= RESOURCE_VISIBLE) break;
        const Ambulance* a = app.sys->findAmbulance(cur->data);
        if (a != nullptr) {
            float rx = ax + 6.f;
            float ry = ay + 34.f + shown * 23.f;
            float rw = aw - 12.f;
            float rh = 20.f;
            bool isHovered = pointInRect(mx, my, rx, ry, rw, rh);
            if (isHovered) {
                sf::RectangleShape hoverBg(sf::Vector2f(rw, rh));
                hoverBg.setPosition(rx, ry);
                hoverBg.setFillColor(sf::Color(38, 46, 64));
                window.draw(hoverBg);
            }
            drawPill(window, font, "A" + intToText(a->id), rx + 2.f, ry + 2.f, 28.f, 16.f,
                     a->isFree ? sf::Color(40, 152, 84) : sf::Color(210, 122, 34), sf::Color::White);
            drawText(window, font, fitText(nodeLabel(*app.sys, a->location), 14),
                     rx + 36.f, ry + 2.f, 12, sf::Color(220, 226, 238));
            drawText(window, font, a->isFree ? "Free" : "Busy",
                     rx + 154.f, ry + 2.f, 12, a->isFree ? sf::Color(110, 225, 145) : sf::Color(245, 170, 75));

            RowHit& hit = app.ambulanceHits[app.ambulanceHitCount++];
            hit.id = a->location;
            hit.x = rx;
            hit.y = ry;
            hit.w = rw;
            hit.h = rh;
        }
        idx++;
        shown++;
    }

    // Hospitals (right)
    const float hx = 1064.f;
    const float hy = 486.f;
    const float hw = 206.f;
    const float hh = 180.f;

    LinkedList<int> hIds;
    app.sys->getHospitalIds(hIds);
    clampScroll(app.hospitalScroll, hIds.size(), RESOURCE_VISIBLE);
    drawPanel(window, font, "Hospitals (" + intToText(hIds.size()) + ")", hx, hy, hw, hh);

    sb.hospUp.setEnabled(app.hospitalScroll > 0);
    sb.hospDown.setEnabled(app.hospitalScroll + RESOURCE_VISIBLE < hIds.size());
    if (hIds.size() > RESOURCE_VISIBLE) {
        sb.hospUp.draw(window);
        sb.hospDown.draw(window);
    }

    app.hospitalHitCount = 0;
    idx = 0;
    shown = 0;
    for (ListNode<int>* cur = hIds.getHead(); cur != nullptr; cur = cur->next) {
        if (idx < app.hospitalScroll) {
            idx++;
            continue;
        }
        if (shown >= RESOURCE_VISIBLE) break;
        const Hospital* h = app.sys->findHospital(cur->data);
        if (h != nullptr) {
            float rx = hx + 6.f;
            float ry = hy + 34.f + shown * 23.f;
            float rw = hw - 12.f;
            float rh = 20.f;
            bool isHovered = pointInRect(mx, my, rx, ry, rw, rh);
            if (isHovered) {
                sf::RectangleShape hoverBg(sf::Vector2f(rw, rh));
                hoverBg.setPosition(rx, ry);
                hoverBg.setFillColor(sf::Color(38, 46, 64));
                window.draw(hoverBg);
            }
            drawPill(window, font, "H" + intToText(h->id), rx + 2.f, ry + 2.f, 28.f, 16.f,
                     h->hasFreeBed() ? sf::Color(195, 52, 62) : sf::Color(105, 42, 48), sf::Color::White);
            drawText(window, font, fitText(nodeLabel(*app.sys, h->location), 13),
                     rx + 36.f, ry + 2.f, 12, sf::Color(220, 226, 238));
            drawText(window, font, intToText(h->availableBeds) + "/" + intToText(h->totalBeds),
                     rx + 156.f, ry + 2.f, 12, h->hasFreeBed() ? sf::Color(235, 240, 248) : sf::Color(245, 115, 115));

            RowHit& hit = app.hospitalHits[app.hospitalHitCount++];
            hit.id = h->location;
            hit.x = rx;
            hit.y = ry;
            hit.w = rw;
            hit.h = rh;
        }
        idx++;
        shown++;
    }
}

// ---------- Dialogs (forms, info, history, confirmations) ----------

enum DialogKind {
    DIALOG_NONE,
    DIALOG_ADD,
    DIALOG_EDIT,
    DIALOG_ROAD,
    DIALOG_INFO,
    DIALOG_HISTORY,
    DIALOG_LOAD,
    DIALOG_EXIT_CONFIRM
};

struct Dialog {
    DialogKind kind;
    std::string title;
    int fieldCount;
    std::string fieldLabels[MAX_FIELDS];
    std::string fieldHints[MAX_FIELDS];
    InputBox fields[MAX_FIELDS];
    int lineCount;
    std::string lines[MAX_LINES];
    std::string error;
    Button actionA;
    Button actionB;
    Button cancelButton;
    bool hasA;
    bool hasB;
    int editCaseId;
    float x;
    float y;
    float w;
    float h;
    float errorY;

    Dialog()
        : kind(DIALOG_NONE), fieldCount(0), lineCount(0), hasA(false), hasB(false),
          editCaseId(NO_ID), x(350.f), y(105.f), w(580.f), h(220.f), errorY(0.f) {}
};

static void startDialog(Dialog& d, DialogKind kind, const std::string& title) {
    d.kind = kind;
    d.title = title;
    d.fieldCount = 0;
    d.lineCount = 0;
    d.error = "";
    d.editCaseId = NO_ID;
    d.w = (kind == DIALOG_HISTORY) ? 660.f : 560.f;
    d.x = (1280.f - d.w) / 2.f;
    d.y = (kind == DIALOG_HISTORY) ? 85.f : 115.f;
    for (int i = 0; i < MAX_FIELDS; i++) {
        d.fields[i].clear();
        d.fieldHints[i] = "";
        d.fields[i].setPlaceholder("");
        d.fields[i].setFocused(false);
    }
}

static void addField(Dialog& d, const std::string& label, const std::string& initialValue,
                     const std::string& hint = "") {
    if (d.fieldCount < MAX_FIELDS) {
        d.fieldLabels[d.fieldCount] = label;
        d.fieldHints[d.fieldCount] = hint;
        d.fields[d.fieldCount].setText(initialValue);
        d.fields[d.fieldCount].setPlaceholder(hint);
        d.fieldCount++;
    }
}

static void addLine(Dialog& d, const std::string& text) {
    if (d.lineCount < MAX_LINES) {
        d.lines[d.lineCount] = text;
        d.lineCount++;
    }
}

static void finishDialog(Dialog& d, const sf::Font& font, const std::string& labelA, ButtonStyle styleA,
                         const std::string& labelB, ButtonStyle styleB, const std::string& cancelLabel) {
    float cursor;
    if (d.fieldCount > 0) {
        for (int i = 0; i < d.fieldCount; i++) {
            d.fields[i].setup(font, d.x + 205.f, d.y + 54.f + i * 44.f, d.w - 225.f, 32.f, 30,
                              d.fieldHints[i]);
            d.fields[i].setFocused(i == 0);
        }
        cursor = d.y + 54.f + d.fieldCount * 44.f;
    } else if (d.kind == DIALOG_HISTORY) {
        cursor = d.y + 54.f + HISTORY_PAGE_SIZE * 27.f + 8.f;
    } else {
        cursor = d.y + 50.f + d.lineCount * 22.f;
    }
    d.errorY = cursor;
    float buttonY = cursor + 26.f;
    float right = d.x + d.w - 20.f;

    d.hasA = !labelA.empty();
    d.hasB = !labelB.empty();
    d.cancelButton.setup(cancelLabel, font, right - 104.f, buttonY, 104.f, 34.f, BTN_NEUTRAL, 14);
    float next = right - 104.f - 10.f;
    if (d.hasB) {
        float bw = (labelB.size() > 11) ? 136.f : 112.f;
        d.actionB.setup(labelB, font, next - bw, buttonY, bw, 34.f, styleB, 14);
        next -= (bw + 10.f);
    }
    if (d.hasA) {
        float aw = (labelA.size() > 11) ? 136.f : 112.f;
        d.actionA.setup(labelA, font, next - aw, buttonY, aw, 34.f, styleA, 14);
    }
    d.h = buttonY + 34.f + 16.f - d.y;
}

static void fillDetails(Dialog& d, const System& sys, const Emergency& e) {
    addLine(d, "Patient:        " + e.patientName);
    addLine(d, "Type:           " + e.emergencyType);
    addLine(d, "Location:       " + nodeLabel(sys, e.location));
    addLine(d, "Severity:       " + intToText(e.severity) + " / 5");
    addLine(d, "Status:         " + statusToString(e.status));
    addLine(d, "Arrival No.:    " + intToText(e.sequence));
    addLine(d, "Ambulance:      " + (e.ambulanceId == NO_ID ? std::string("none") : "A" + intToText(e.ambulanceId)));
    addLine(d, "Hospital:       " + (e.hospitalId == NO_ID ? std::string("none") : "H" + intToText(e.hospitalId)));
    addLine(d, "Status history:");
    for (ListNode<StatusEntry>* entry = e.history.getHead(); entry != nullptr; entry = entry->next) {
        addLine(d, "   - " + statusToString(entry->data.status) + "  (event #" + intToText(entry->data.eventNumber) + ")");
    }
}

static void openDetailsDialog(Dialog& d, const sf::Font& font, const System& sys, const Emergency& e) {
    startDialog(d, DIALOG_INFO, "Case #" + intToText(e.id) + " Details");
    fillDetails(d, sys, e);
    finishDialog(d, font, "", BTN_NEUTRAL, "", BTN_NEUTRAL, "Close");
}

static void openHistoryDialog(Dialog& d, AppState& app, const sf::Font& font) {
    LinkedList<int> ids;
    app.sys->getDischargedIds(ids);
    int totalPages = (ids.size() + HISTORY_PAGE_SIZE - 1) / HISTORY_PAGE_SIZE;
    if (totalPages < 1) totalPages = 1;
    if (app.historyPage >= totalPages) app.historyPage = totalPages - 1;
    if (app.historyPage < 0) app.historyPage = 0;

    std::string title = "Discharged History (" + intToText(ids.size()) + " cases, page "
                        + intToText(app.historyPage + 1) + "/" + intToText(totalPages) + ")";
    startDialog(d, DIALOG_HISTORY, title);
    finishDialog(d, font, "Prev", BTN_NEUTRAL, "Next", BTN_NEUTRAL, "Close");
    d.actionA.setEnabled(app.historyPage > 0);
    d.actionB.setEnabled(app.historyPage + 1 < totalPages);
}

static void drawDialog(sf::RenderWindow& window, const sf::Font& font, Dialog& d, AppState& app,
                       float mx, float my) {
    sf::RectangleShape shade(sf::Vector2f(1280.f, 700.f));
    shade.setFillColor(sf::Color(0, 0, 0, 165));
    window.draw(shade);

    sf::RectangleShape box(sf::Vector2f(d.w, d.h));
    box.setPosition(d.x, d.y);
    box.setFillColor(sf::Color(30, 36, 50));
    box.setOutlineThickness(2.f);
    box.setOutlineColor(sf::Color(110, 150, 215));
    window.draw(box);

    sf::RectangleShape titleBg(sf::Vector2f(d.w, 40.f));
    titleBg.setPosition(d.x, d.y);
    titleBg.setFillColor(sf::Color(38, 46, 64));
    window.draw(titleBg);

    drawText(window, font, d.title, d.x + 18.f, d.y + 9.f, 18, sf::Color(165, 205, 255));

    if (d.kind == DIALOG_HISTORY) {
        LinkedList<int> ids;
        app.sys->getDischargedIds(ids);
        app.historyHitCount = 0;
        if (ids.isEmpty()) {
            drawText(window, font, "No discharged cases in history yet.", d.x + 20.f, d.y + 62.f, 15,
                     sf::Color(165, 175, 195));
        } else {
            drawText(window, font, "Click any row to view its full details and status timeline.",
                     d.x + 20.f, d.y + 44.f, 12, sf::Color(150, 165, 190));
            int startIdx = app.historyPage * HISTORY_PAGE_SIZE;
            int idx = 0;
            int shown = 0;
            for (ListNode<int>* cur = ids.getHead(); cur != nullptr; cur = cur->next) {
                if (idx < startIdx) {
                    idx++;
                    continue;
                }
                if (shown >= HISTORY_PAGE_SIZE) break;
                const Emergency* e = app.sys->findEmergency(cur->data);
                if (e != nullptr) {
                    float rx = d.x + 16.f;
                    float ry = d.y + 64.f + shown * 26.f;
                    float rw = d.w - 32.f;
                    float rh = 23.f;
                    bool hovered = pointInRect(mx, my, rx, ry, rw, rh);

                    sf::RectangleShape row(sf::Vector2f(rw, rh));
                    row.setPosition(rx, ry);
                    row.setFillColor(hovered ? sf::Color(48, 62, 88) : sf::Color(35, 42, 58));
                    window.draw(row);

                    drawText(window, font, "#" + intToText(e->id), rx + 8.f, ry + 3.f, 13, sf::Color::White);
                    drawText(window, font, fitText(e->patientName, 14), rx + 70.f, ry + 3.f, 13,
                             sf::Color(230, 235, 245));
                    drawText(window, font, fitText(e->emergencyType, 16), rx + 195.f, ry + 3.f, 13,
                             sf::Color(190, 200, 220));
                    drawPill(window, font, "S" + intToText(e->severity), rx + 350.f, ry + 2.f, 28.f, 18.f,
                             severityColor(e->severity), sf::Color(18, 22, 30));
                    drawText(window, font, "A" + intToText(e->ambulanceId) + " -> H" + intToText(e->hospitalId),
                             rx + 394.f, ry + 3.f, 13, sf::Color(170, 210, 235));
                    drawText(window, font, "View >", rx + rw - 54.f, ry + 3.f, 12,
                             hovered ? sf::Color(135, 200, 255) : sf::Color(130, 145, 170));

                    RowHit& hit = app.historyHits[app.historyHitCount++];
                    hit.id = e->id;
                    hit.x = rx;
                    hit.y = ry;
                    hit.w = rw;
                    hit.h = rh;
                }
                idx++;
                shown++;
            }
        }
    } else {
        for (int i = 0; i < d.fieldCount; i++) {
            drawText(window, font, d.fieldLabels[i], d.x + 20.f, d.y + 60.f + i * 44.f, 14,
                     sf::Color(215, 222, 235));
            d.fields[i].draw(window);
        }
        for (int i = 0; i < d.lineCount; i++) {
            drawText(window, font, d.lines[i], d.x + 20.f, d.y + 52.f + i * 22.f, 14,
                     sf::Color(228, 232, 242));
        }
    }

    if (!d.error.empty()) {
        drawText(window, font, d.error, d.x + 20.f, d.errorY + 2.f, 13, sf::Color(255, 118, 118));
    }
    if (d.hasA) {
        d.actionA.draw(window);
    }
    if (d.hasB) {
        d.actionB.draw(window);
    }
    d.cancelButton.draw(window);
}

static bool submitDialog(Dialog& d, int which, AppState& app, const sf::Font& font, InputBox& caseIdBox) {
    std::string message;

    if (d.kind == DIALOG_ADD) {
        int id = 0;
        int node = 0;
        int severity = 0;
        if (!parseWholeNumber(trimText(d.fields[0].getText()), id)
            || !parseWholeNumber(trimText(d.fields[3].getText()), node)
            || !parseWholeNumber(trimText(d.fields[4].getText()), severity)) {
            d.error = "Case ID, location and severity must be whole numbers.";
            return false;
        }
        bool ok = app.sys->addEmergency(id, trimText(d.fields[1].getText()), trimText(d.fields[2].getText()),
                                        node, severity, message);
        if (!ok) {
            d.error = message;
            return false;
        }
        app.dirty = true;
        selectCase(app, caseIdBox, id);
        setStatus(app, STATUS_OK, message);
        return true;
    }

    if (d.kind == DIALOG_EDIT) {
        int node = 0;
        int severity = 0;
        if (!parseWholeNumber(trimText(d.fields[2].getText()), node)
            || !parseWholeNumber(trimText(d.fields[3].getText()), severity)) {
            d.error = "Location and severity must be whole numbers.";
            return false;
        }
        bool ok = app.sys->editWaitingCase(d.editCaseId, trimText(d.fields[0].getText()),
                                           trimText(d.fields[1].getText()), node, severity, message);
        if (!ok) {
            d.error = message;
            return false;
        }
        app.dirty = true;
        setStatus(app, STATUS_OK, message);
        return true;
    }

    if (d.kind == DIALOG_ROAD) {
        int a = 0;
        int b = 0;
        if (!parseWholeNumber(trimText(d.fields[0].getText()), a)
            || !parseWholeNumber(trimText(d.fields[1].getText()), b)) {
            d.error = "Both node numbers must be whole numbers.";
            return false;
        }
        bool ok = (which == 0) ? app.sys->closeRoad(a, b, message) : app.sys->reopenRoad(a, b, message);
        if (!ok) {
            d.error = message;
            return false;
        }
        app.dirty = true;
        setStatus(app, STATUS_OK, message);
        return true;
    }

    if (d.kind == DIALOG_HISTORY) {
        if (which == 0 && app.historyPage > 0) {
            app.historyPage--;
        } else if (which == 1) {
            app.historyPage++;
        }
        openHistoryDialog(d, app, font);
        return false; // keep history dialog open on page change
    }

    if (d.kind == DIALOG_LOAD) {
        System* fresh = loadSystem(app.folder, message);
        if (fresh == nullptr) {
            setStatus(app, STATUS_ERR, "Load failed: " + message + " Current data kept.");
            return true;
        }
        delete app.sys;
        app.sys = fresh;
        app.hasRoute = false;
        app.dirty = false;
        app.selectedNode = -1;
        app.waitingScroll = 0;
        app.progressScroll = 0;
        app.ambulanceScroll = 0;
        app.hospitalScroll = 0;
        selectCase(app, caseIdBox, NO_ID);
        setStatus(app, STATUS_OK, message);
        return true;
    }

    if (d.kind == DIALOG_EXIT_CONFIRM) {
        if (which == 0) {
            if (!saveSystem(*app.sys, app.folder, message)) {
                d.error = message;
                return false;
            }
            app.dirty = false;
        }
        app.shouldClose = true;
        return true;
    }

    return true;
}

static void handleDialogEvent(const sf::Event& event, Dialog& d, AppState& app, const sf::Font& font,
                              InputBox& caseIdBox) {
    if (event.type == sf::Event::KeyPressed) {
        if (event.key.code == sf::Keyboard::Escape) {
            d.kind = DIALOG_NONE;
        } else if (event.key.code == sf::Keyboard::Return) {
            if (!d.hasA) {
                d.kind = DIALOG_NONE;
            } else if (!d.hasB) {
                if (submitDialog(d, 0, app, font, caseIdBox)) {
                    d.kind = DIALOG_NONE;
                }
            }
        } else if (event.key.code == sf::Keyboard::Tab && d.fieldCount > 0) {
            int current = 0;
            for (int i = 0; i < d.fieldCount; i++) {
                if (d.fields[i].isFocused()) {
                    current = i;
                }
            }
            int step = event.key.shift ? (d.fieldCount - 1) : 1;
            int next = (current + step) % d.fieldCount;
            for (int i = 0; i < d.fieldCount; i++) {
                d.fields[i].setFocused(i == next);
            }
        }
        return;
    }

    if (event.type == sf::Event::MouseWheelScrolled && d.kind == DIALOG_HISTORY) {
        if (event.mouseWheelScroll.delta < 0) {
            if (d.actionB.isEnabled()) {
                submitDialog(d, 1, app, font, caseIdBox);
            }
        } else if (event.mouseWheelScroll.delta > 0) {
            if (d.actionA.isEnabled()) {
                submitDialog(d, 0, app, font, caseIdBox);
            }
        }
        return;
    }

    for (int i = 0; i < d.fieldCount; i++) {
        d.fields[i].handleEvent(event);
    }

    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
        float mx = static_cast<float>(event.mouseButton.x);
        float my = static_cast<float>(event.mouseButton.y);
        if (d.cancelButton.contains(mx, my)) {
            d.kind = DIALOG_NONE;
            return;
        }
        if (d.hasA && d.actionA.contains(mx, my)) {
            if (submitDialog(d, 0, app, font, caseIdBox)) {
                d.kind = DIALOG_NONE;
            }
            return;
        }
        if (d.hasB && d.actionB.contains(mx, my)) {
            if (submitDialog(d, 1, app, font, caseIdBox)) {
                d.kind = DIALOG_NONE;
            }
            return;
        }
        if (d.kind == DIALOG_HISTORY) {
            for (int i = 0; i < app.historyHitCount; i++) {
                const RowHit& hit = app.historyHits[i];
                if (pointInRect(mx, my, hit.x, hit.y, hit.w, hit.h)) {
                    const Emergency* e = app.sys->findEmergency(hit.id);
                    if (e != nullptr) {
                        selectCase(app, caseIdBox, e->id);
                        openDetailsDialog(d, font, *app.sys, *e);
                    }
                    return;
                }
            }
        }
    }
}

// ---------- Action triggers ----------

static void openAddDialog(Dialog& dialog, const AppState& app, const sf::Font& font) {
    int lastNode = app.sys->getGraph().getNodeCount() - 1;
    startDialog(dialog, DIALOG_ADD, "Add Emergency Case");
    addField(dialog, "Case ID", "", "Positive whole number (e.g. 104)");
    addField(dialog, "Patient name", "", "One word (use _ for spaces)");
    addField(dialog, "Emergency type", "", "One word (e.g. Heart_attack)");
    std::string initialNode = (app.selectedNode >= 0) ? intToText(app.selectedNode) : "";
    addField(dialog, "Location (0-" + intToText(lastNode) + ")", initialNode,
             "Node number 0 to " + intToText(lastNode));
    addField(dialog, "Severity (1-5)", "", "1 = minor ... 5 = critical");
    finishDialog(dialog, font, "Add Case", BTN_SUCCESS, "", BTN_NEUTRAL, "Cancel");
}

static void openRoadDialog(Dialog& dialog, const AppState& app, const sf::Font& font, int nodeA, int nodeB) {
    startDialog(dialog, DIALOG_ROAD, "Close or Reopen a Road");
    std::string aText = (nodeA >= 0) ? intToText(nodeA) : "";
    std::string bText = (nodeB >= 0) ? intToText(nodeB) : "";
    addField(dialog, "First node", aText, "Node ID (e.g. 0)");
    addField(dialog, "Second node", bText, "Connected node ID (e.g. 3)");
    if (nodeA >= 0 && nodeB >= 0 && app.sys->getGraph().roadExists(nodeA, nodeB)) {
        bool open = app.sys->getGraph().isRoadOpen(nodeA, nodeB);
        finishDialog(dialog, font, "Close Road", open ? BTN_DANGER : BTN_NEUTRAL,
                     "Reopen Road", open ? BTN_NEUTRAL : BTN_SUCCESS, "Cancel");
        dialog.actionA.setEnabled(open);
        dialog.actionB.setEnabled(!open);
    } else {
        finishDialog(dialog, font, "Close Road", BTN_DANGER, "Reopen Road", BTN_SUCCESS, "Cancel");
    }
}

static void openEditDialogForSelected(Dialog& dialog, AppState& app, const sf::Font& font) {
    const Emergency* e = (app.selectedCaseId != NO_ID) ? app.sys->findEmergency(app.selectedCaseId) : nullptr;
    if (e == nullptr) {
        setStatus(app, STATUS_ERR, "Select a waiting case first.");
        return;
    }
    if (e->status != WAITING) {
        setStatus(app, STATUS_ERR, "Case #" + intToText(e->id) + " is " + statusToString(e->status)
                  + ", so it can no longer be edited.");
        return;
    }
    int lastNode = app.sys->getGraph().getNodeCount() - 1;
    startDialog(dialog, DIALOG_EDIT, "Edit Waiting Case #" + intToText(e->id));
    dialog.editCaseId = e->id;
    addField(dialog, "Patient name", e->patientName, "One word");
    addField(dialog, "Emergency type", e->emergencyType, "One word");
    addField(dialog, "Location (0-" + intToText(lastNode) + ")", intToText(e->location),
             "0-" + intToText(lastNode));
    addField(dialog, "Severity (1-5)", intToText(e->severity), "1-5");
    finishDialog(dialog, font, "Save Changes", BTN_PRIMARY, "", BTN_NEUTRAL, "Cancel");
}

static void searchFromBox(AppState& app, Dialog& dialog, const sf::Font& font, const InputBox& caseIdBox) {
    int id = 0;
    if (!parseWholeNumber(trimText(caseIdBox.getText()), id)) {
        setStatus(app, STATUS_ERR, "Type a whole-number Case ID in the search box first.");
        return;
    }
    const Emergency* e = app.sys->findEmergency(id);
    if (e == nullptr) {
        setStatus(app, STATUS_ERR, "No case with ID " + intToText(id) + " exists.");
        return;
    }
    app.selectedCaseId = id;
    openDetailsDialog(dialog, font, *app.sys, *e);
}

// ---------- Main ----------

int main(int argc, char* argv[]) {
    std::string folder = "data";
    if (argc > 1) {
        folder = argv[1];
    }

    AppState app;
    app.folder = folder;
    std::string initMessage;
    app.sys = loadSystem(folder, initMessage);
    if (app.sys == nullptr) {
        std::cout << "PulsePath could not start: " << initMessage << std::endl;
        return 1;
    }
    setStatus(app, STATUS_OK, initMessage);

    sf::Font font;
    if (!font.loadFromFile("assets/arial.ttf")) {
        std::cout << "Could not load assets/arial.ttf. Run from the PulsePath folder." << std::endl;
        delete app.sys;
        return 1;
    }

    sf::RenderWindow window(sf::VideoMode(1280, 700), "PulsePath - Emergency Dispatch",
                            sf::Style::Titlebar | sf::Style::Close);
    window.setFramerateLimit(60);

    // Top toolbar buttons
    Button addBtn, dispatchBtn, roadsBtn, historyBtn, saveBtn, loadBtn, searchBtn, clearBtn, hideRouteBtn;
    addBtn.setup("+ Add Case", font, 132.f, 8.f, 96.f, 36.f, BTN_SUCCESS, 14);
    dispatchBtn.setup("Dispatch Next", font, 234.f, 8.f, 112.f, 36.f, BTN_PRIMARY, 14);
    roadsBtn.setup("Roads", font, 352.f, 8.f, 74.f, 36.f, BTN_NEUTRAL, 14);
    historyBtn.setup("History", font, 432.f, 8.f, 78.f, 36.f, BTN_NEUTRAL, 14);
    saveBtn.setup("Save", font, 516.f, 8.f, 68.f, 36.f, BTN_NEUTRAL, 14);
    loadBtn.setup("Load", font, 590.f, 8.f, 68.f, 36.f, BTN_NEUTRAL, 14);

    InputBox caseIdBox;
    caseIdBox.setup(font, 1028.f, 8.f, 110.f, 36.f, 9, "Case ID");
    searchBtn.setup("Search", font, 1144.f, 8.f, 74.f, 36.f, BTN_PRIMARY, 14);
    clearBtn.setup("Clear", font, 1222.f, 8.f, 48.f, 36.f, BTN_NEUTRAL, 13);
    hideRouteBtn.setup("Hide Route", font, 742.f, 66.f, 88.f, 24.f, BTN_NEUTRAL, 12);

    // Sidebar scroll & selected-case action buttons
    SidebarWidgets sb;
    sb.waitUp.setup("^", font, 1214.f, 62.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.waitDown.setup("v", font, 1240.f, 62.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.progUp.setup("^", font, 1214.f, 244.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.progDown.setup("v", font, 1240.f, 244.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.ambUp.setup("^", font, 1004.f, 490.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.ambDown.setup("v", font, 1030.f, 490.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.hospUp.setup("^", font, 1216.f, 490.f, 22.f, 20.f, BTN_NEUTRAL, 12);
    sb.hospDown.setup("v", font, 1242.f, 490.f, 22.f, 20.f, BTN_NEUTRAL, 12);

    sb.selDetails.setup("Details", font, 865.f, 444.f, 86.f, 28.f, BTN_NEUTRAL, 13);
    sb.selEdit.setup("Edit", font, 959.f, 444.f, 82.f, 28.f, BTN_PRIMARY, 13);
    sb.selCancel.setup("Cancel Case", font, 1049.f, 444.f, 104.f, 28.f, BTN_DANGER, 13);
    sb.selDeliver.setup("Mark Delivered", font, 959.f, 444.f, 136.f, 28.f, BTN_SUCCESS, 13);
    sb.selDischarge.setup("Discharge Patient", font, 959.f, 444.f, 152.f, 28.f, BTN_PRIMARY, 13);

    Dialog dialog;

    while (window.isOpen() && !app.shouldClose) {
        MapTransform mapT = computeMapTransform(app.sys->getGraph());

        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed) {
                if (app.dirty && dialog.kind != DIALOG_EXIT_CONFIRM) {
                    startDialog(dialog, DIALOG_EXIT_CONFIRM, "Unsaved Changes");
                    addLine(dialog, "You have unsaved changes in the current dispatch session.");
                    addLine(dialog, "Would you like to save before exiting?");
                    finishDialog(dialog, font, "Save & Exit", BTN_SUCCESS, "Discard & Exit", BTN_DANGER, "Cancel");
                } else {
                    window.close();
                }
                continue;
            }

            if (dialog.kind != DIALOG_NONE) {
                handleDialogEvent(event, dialog, app, font, caseIdBox);
                continue;
            }

            std::string prevBoxText = caseIdBox.getText();
            caseIdBox.handleEvent(event);
            if (caseIdBox.getText() != prevBoxText) {
                int typedId = 0;
                if (parseWholeNumber(trimText(caseIdBox.getText()), typedId)
                    && app.sys->findEmergency(typedId) != nullptr) {
                    app.selectedCaseId = typedId;
                } else if (trimText(caseIdBox.getText()).empty()) {
                    app.selectedCaseId = NO_ID;
                }
            }

            if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Return
                && caseIdBox.isFocused()) {
                searchFromBox(app, dialog, font, caseIdBox);
                continue;
            }

            if (event.type == sf::Event::MouseWheelScrolled) {
                float mx = static_cast<float>(event.mouseWheelScroll.x);
                float my = static_cast<float>(event.mouseWheelScroll.y);
                int step = (event.mouseWheelScroll.delta > 0) ? -1 : 1;
                if (pointInRect(mx, my, 853.f, 58.f, 417.f, 176.f)) {
                    app.waitingScroll += step;
                } else if (pointInRect(mx, my, 853.f, 240.f, 417.f, 148.f)) {
                    app.progressScroll += step;
                } else if (pointInRect(mx, my, 853.f, 486.f, 205.f, 180.f)) {
                    app.ambulanceScroll += step;
                } else if (pointInRect(mx, my, 1064.f, 486.f, 206.f, 180.f)) {
                    app.hospitalScroll += step;
                }
                continue;
            }

            if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                float mx = static_cast<float>(event.mouseButton.x);
                float my = static_cast<float>(event.mouseButton.y);
                std::string message;

                // Toolbar buttons
                if (addBtn.contains(mx, my)) {
                    openAddDialog(dialog, app, font);
                } else if (dispatchBtn.contains(mx, my)) {
                    DispatchInfo info;
                    if (app.sys->dispatchNext(info, message)) {
                        app.route = info;
                        app.hasRoute = true;
                        app.dirty = true;
                        selectCase(app, caseIdBox, info.caseId);
                        setStatus(app, STATUS_OK, message);
                    } else {
                        setStatus(app, STATUS_WARN, "Not dispatched: " + message);
                    }
                } else if (roadsBtn.contains(mx, my)) {
                    openRoadDialog(dialog, app, font, -1, -1);
                } else if (historyBtn.contains(mx, my)) {
                    app.historyPage = 0;
                    openHistoryDialog(dialog, app, font);
                } else if (saveBtn.contains(mx, my)) {
                    if (saveSystem(*app.sys, app.folder, message)) {
                        app.dirty = false;
                        setStatus(app, STATUS_OK, message);
                    } else {
                        setStatus(app, STATUS_ERR, message);
                    }
                } else if (loadBtn.contains(mx, my)) {
                    startDialog(dialog, DIALOG_LOAD, "Reload Saved Data");
                    addLine(dialog, "Loading replaces everything currently in memory.");
                    addLine(dialog, "Any unsaved changes will be lost.");
                    finishDialog(dialog, font, "Reload", BTN_WARNING, "", BTN_NEUTRAL, "Cancel");
                } else if (searchBtn.contains(mx, my)) {
                    searchFromBox(app, dialog, font, caseIdBox);
                } else if (clearBtn.contains(mx, my)) {
                    selectCase(app, caseIdBox, NO_ID);
                    app.selectedNode = -1;
                    app.hasRoute = false;
                    setStatus(app, STATUS_INFO, "Selection cleared.");
                } else if (app.hasRoute && hideRouteBtn.contains(mx, my)) {
                    app.hasRoute = false;
                }
                // Sidebar scroll buttons
                else if (sb.waitUp.contains(mx, my)) {
                    app.waitingScroll--;
                } else if (sb.waitDown.contains(mx, my)) {
                    app.waitingScroll++;
                } else if (sb.progUp.contains(mx, my)) {
                    app.progressScroll--;
                } else if (sb.progDown.contains(mx, my)) {
                    app.progressScroll++;
                } else if (sb.ambUp.contains(mx, my)) {
                    app.ambulanceScroll--;
                } else if (sb.ambDown.contains(mx, my)) {
                    app.ambulanceScroll++;
                } else if (sb.hospUp.contains(mx, my)) {
                    app.hospitalScroll--;
                } else if (sb.hospDown.contains(mx, my)) {
                    app.hospitalScroll++;
                }
                // Selected case contextual buttons
                else {
                    const Emergency* sel = (app.selectedCaseId != NO_ID)
                                           ? app.sys->findEmergency(app.selectedCaseId)
                                           : nullptr;
                    if (sel != nullptr && sb.selDetails.contains(mx, my)) {
                        openDetailsDialog(dialog, font, *app.sys, *sel);
                    } else if (sel != nullptr && sel->status == WAITING && sb.selEdit.contains(mx, my)) {
                        openEditDialogForSelected(dialog, app, font);
                    } else if (sel != nullptr && sel->status == WAITING && sb.selCancel.contains(mx, my)) {
                        if (app.sys->cancelWaitingCase(sel->id, message)) {
                            app.dirty = true;
                            selectCase(app, caseIdBox, NO_ID);
                            setStatus(app, STATUS_OK, message);
                        } else {
                            setStatus(app, STATUS_ERR, message);
                        }
                    } else if (sel != nullptr && sel->status == DISPATCHED && sb.selDeliver.contains(mx, my)) {
                        int id = sel->id;
                        if (app.sys->markDelivered(id, message)) {
                            app.dirty = true;
                            if (app.hasRoute && app.route.caseId == id) {
                                app.hasRoute = false;
                            }
                            setStatus(app, STATUS_OK, message);
                        } else {
                            setStatus(app, STATUS_ERR, message);
                        }
                    } else if (sel != nullptr && sel->status == DELIVERED && sb.selDischarge.contains(mx, my)) {
                        if (app.sys->dischargePatient(sel->id, message)) {
                            app.dirty = true;
                            setStatus(app, STATUS_OK, message);
                        } else {
                            setStatus(app, STATUS_ERR, message);
                        }
                    }
                    // Sidebar row clicks
                    else {
                        bool handled = false;
                        for (int i = 0; i < app.waitingHitCount; i++) {
                            const RowHit& hit = app.waitingHits[i];
                            if (pointInRect(mx, my, hit.x, hit.y, hit.w, hit.h)) {
                                bool dbl = (app.lastClickedCaseId == hit.id
                                            && app.clickClock.getElapsedTime().asMilliseconds() < 400);
                                app.lastClickedCaseId = hit.id;
                                app.clickClock.restart();
                                selectCase(app, caseIdBox, hit.id);
                                const Emergency* e = app.sys->findEmergency(hit.id);
                                if (e != nullptr) {
                                    app.selectedNode = e->location;
                                    if (dbl) {
                                        openDetailsDialog(dialog, font, *app.sys, *e);
                                    }
                                }
                                handled = true;
                                break;
                            }
                        }
                        if (!handled) {
                            for (int i = 0; i < app.progressHitCount; i++) {
                                const RowHit& hit = app.progressHits[i];
                                if (pointInRect(mx, my, hit.x, hit.y, hit.w, hit.h)) {
                                    bool dbl = (app.lastClickedCaseId == hit.id
                                                && app.clickClock.getElapsedTime().asMilliseconds() < 400);
                                    app.lastClickedCaseId = hit.id;
                                    app.clickClock.restart();
                                    selectCase(app, caseIdBox, hit.id);
                                    const Emergency* e = app.sys->findEmergency(hit.id);
                                    if (e != nullptr) {
                                        app.selectedNode = e->location;
                                        if (dbl) {
                                            openDetailsDialog(dialog, font, *app.sys, *e);
                                        }
                                    }
                                    handled = true;
                                    break;
                                }
                            }
                        }
                        if (!handled) {
                            for (int i = 0; i < app.ambulanceHitCount; i++) {
                                const RowHit& hit = app.ambulanceHits[i];
                                if (pointInRect(mx, my, hit.x, hit.y, hit.w, hit.h)) {
                                    app.selectedNode = hit.id;
                                    handled = true;
                                    break;
                                }
                            }
                        }
                        if (!handled) {
                            for (int i = 0; i < app.hospitalHitCount; i++) {
                                const RowHit& hit = app.hospitalHits[i];
                                if (pointInRect(mx, my, hit.x, hit.y, hit.w, hit.h)) {
                                    app.selectedNode = hit.id;
                                    handled = true;
                                    break;
                                }
                            }
                        }
                        // Map clicks (node selection or road toggle)
                        if (!handled && pointInRect(mx, my, 10.f, 94.f, 835.f, 548.f)) {
                            updateMapHover(app, mapT, mx, my);
                            if (app.hoveredNode != -1) {
                                app.selectedNode = app.hoveredNode;
                                // If a waiting/active case sits at this node, select it conveniently
                                LinkedList<int> activeIds;
                                app.sys->getActiveCaseIds(activeIds);
                                for (ListNode<int>* cur = activeIds.getHead(); cur != nullptr; cur = cur->next) {
                                    const Emergency* e = app.sys->findEmergency(cur->data);
                                    if (e != nullptr && e->location == app.selectedNode) {
                                        selectCase(app, caseIdBox, e->id);
                                        break;
                                    }
                                }
                                setStatus(app, STATUS_INFO, "Selected node " + nodeLabel(*app.sys, app.selectedNode)
                                          + ". Click '+ Add Case' to prefill this location.");
                            } else if (app.hoveredRoadA != -1 && app.hoveredRoadB != -1) {
                                openRoadDialog(dialog, app, font, app.hoveredRoadA, app.hoveredRoadB);
                            } else {
                                app.selectedNode = -1;
                            }
                        }
                    }
                }
            }
        }

        // Dynamic button states & hover updates
        dispatchBtn.setEnabled(app.sys->getWaitingCount() > 0);
        saveBtn.setStyle(app.dirty ? BTN_WARNING : BTN_NEUTRAL);

        sf::Vector2i mouse = sf::Mouse::getPosition(window);
        float mx = static_cast<float>(mouse.x);
        float my = static_cast<float>(mouse.y);

        if (dialog.kind != DIALOG_NONE) {
            app.hoveredNode = -1;
            app.hoveredRoadA = -1;
            app.hoveredRoadB = -1;
            dialog.cancelButton.updateHover(mx, my);
            if (dialog.hasA) dialog.actionA.updateHover(mx, my);
            if (dialog.hasB) dialog.actionB.updateHover(mx, my);
        } else {
            updateMapHover(app, mapT, mx, my);
            addBtn.updateHover(mx, my);
            dispatchBtn.updateHover(mx, my);
            roadsBtn.updateHover(mx, my);
            historyBtn.updateHover(mx, my);
            saveBtn.updateHover(mx, my);
            loadBtn.updateHover(mx, my);
            searchBtn.updateHover(mx, my);
            clearBtn.updateHover(mx, my);
            if (app.hasRoute) hideRouteBtn.updateHover(mx, my);

            sb.waitUp.updateHover(mx, my);
            sb.waitDown.updateHover(mx, my);
            sb.progUp.updateHover(mx, my);
            sb.progDown.updateHover(mx, my);
            sb.ambUp.updateHover(mx, my);
            sb.ambDown.updateHover(mx, my);
            sb.hospUp.updateHover(mx, my);
            sb.hospDown.updateHover(mx, my);

            sb.selDetails.updateHover(mx, my);
            sb.selEdit.updateHover(mx, my);
            sb.selCancel.updateHover(mx, my);
            sb.selDeliver.updateHover(mx, my);
            sb.selDischarge.updateHover(mx, my);
        }

        // ---------- Render ----------
        window.clear(sf::Color(15, 18, 26));

        // Top toolbar background
        sf::RectangleShape topBar(sf::Vector2f(1280.f, 52.f));
        topBar.setFillColor(sf::Color(24, 29, 40));
        window.draw(topBar);
        sf::RectangleShape topLine(sf::Vector2f(1280.f, 1.f));
        topLine.setPosition(0.f, 51.f);
        topLine.setFillColor(sf::Color(58, 70, 92));
        window.draw(topLine);

        // Brand badge
        sf::RectangleShape brandAccent(sf::Vector2f(4.f, 28.f));
        brandAccent.setPosition(12.f, 12.f);
        brandAccent.setFillColor(sf::Color(65, 175, 245));
        window.draw(brandAccent);
        drawText(window, font, "PulsePath", 22.f, 11.f, 18, sf::Color::White);
        drawText(window, font, "Dispatch", 22.f, 30.f, 11, sf::Color(135, 175, 225));

        addBtn.draw(window);
        dispatchBtn.draw(window);
        roadsBtn.draw(window);
        historyBtn.draw(window);
        saveBtn.draw(window);
        loadBtn.draw(window);

        // Live summary stats in toolbar
        int freeAmb = 0;
        LinkedList<int> aIds;
        app.sys->getAmbulanceIds(aIds);
        for (ListNode<int>* cur = aIds.getHead(); cur != nullptr; cur = cur->next) {
            const Ambulance* a = app.sys->findAmbulance(cur->data);
            if (a != nullptr && a->isFree) freeAmb++;
        }
        std::string statsText = "Wait: " + intToText(app.sys->getWaitingCount())
                                + "   Active: " + intToText(app.sys->getActiveCount())
                                + "   Free Amb: " + intToText(freeAmb) + "/" + intToText(aIds.size());
        drawText(window, font, statsText, 676.f, 17.f, 13, sf::Color(180, 195, 220));
        if (app.dirty) {
            drawText(window, font, "* Unsaved", 900.f, 17.f, 12, sf::Color(245, 185, 80));
        }

        drawText(window, font, "ID:", 1002.f, 16.f, 14, sf::Color(190, 200, 220));
        caseIdBox.draw(window);
        searchBtn.draw(window);
        clearBtn.draw(window);

        drawMap(window, font, app, mapT, hideRouteBtn);
        drawWaitingPanel(window, font, app, sb, mx, my);
        drawInProgressPanel(window, font, app, sb, mx, my);
        drawSelectedPanel(window, font, app, sb);
        drawResourcePanels(window, font, app, sb, mx, my);

        // Status bar
        sf::RectangleShape statusBar(sf::Vector2f(1260.f, 24.f));
        statusBar.setPosition(10.f, 672.f);
        statusBar.setFillColor(sf::Color(26, 31, 43));
        statusBar.setOutlineThickness(1.f);
        statusBar.setOutlineColor(sf::Color(55, 66, 86));
        window.draw(statusBar);

        sf::CircleShape dot(4.5f);
        dot.setPosition(18.f, 679.5f);
        sf::Color statusColor(220, 226, 238);
        if (app.statusKind == STATUS_OK) {
            dot.setFillColor(sf::Color(70, 205, 120));
            statusColor = sf::Color(195, 240, 210);
        } else if (app.statusKind == STATUS_WARN) {
            dot.setFillColor(sf::Color(240, 175, 65));
            statusColor = sf::Color(250, 215, 145);
        } else if (app.statusKind == STATUS_ERR) {
            dot.setFillColor(sf::Color(235, 85, 85));
            statusColor = sf::Color(255, 150, 150);
        } else {
            dot.setFillColor(sf::Color(100, 175, 245));
        }
        window.draw(dot);
        drawText(window, font, fitText(app.status, 145), 32.f, 675.f, 13, statusColor);

        if (dialog.kind != DIALOG_NONE) {
            drawDialog(window, font, dialog, app, mx, my);
        } else {
            drawMapTooltip(window, font, app, mx, my);
        }

        window.display();
    }

    delete app.sys;
    return 0;
}
