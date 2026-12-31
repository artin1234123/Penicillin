#include "../core.h"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace ink;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << "FAIL " << __LINE__ << ": " #x "\n";                        \
      std::exit(1);                                                            \
    }                                                                          \
  } while (false)
Stroke shape(Tool t, Point a = {0, 0}, Point b = {100, 50}, float width = 2) {
  return {t, 0xff12abcdU, width, {a, b}};
}
void geometry() {
  auto pencil = shape(Tool::Pencil);
  CHECK(hitTest(pencil, {50, 25}, 0));
  CHECK(!hitTest(pencil, {50, 30}, 0));
  pencil.points = {{0, 0}, {10, 0}, {10, 10}};
  CHECK(hitTest(pencil, {10, 5}, 0));
  CHECK(!hitTest(pencil, {5, 5}, 0));
  pencil.points = {{10, 10}};
  CHECK(hitTest(pencil, {11, 10}, 0));
  CHECK(!hitTest(pencil, {12, 10}, 0));
  auto line = shape(Tool::Line, {10, 10}, {10, 10});
  CHECK(hitTest(line, {10, 10}, 0));
  CHECK(!hitTest(line, {12, 10}, 0));
  CHECK(hitTest(shape(Tool::Line, {0, 0}, {10, 0}, 10), {5, 6}, 1));
  CHECK(!hitTest(line, {10, 10}, -1));
  CHECK(!hitTest(line, {std::numeric_limits<float>::quiet_NaN(), 0}, 1));
  auto rect = shape(Tool::Rectangle, {100, 50}, {0, 0});
  CHECK(hitTest(rect, {50, 0}, 0));
  CHECK(hitTest(rect, {0, 25}, 0));
  CHECK(hitTest(rect, {100, 25}, 0));
  CHECK(hitTest(rect, {50, 50}, 0));
  CHECK(!hitTest(rect, {50, 25}, 0));
  for (int sx : {-1, 1})
    for (int sy : {-1, 1}) {
      auto square =
          shape(Tool::Square, {0, 0}, {float(100 * sx), float(50 * sy)});
      auto r = bounds(square);
      CHECK(r.right - r.left == 100);
      CHECK(r.bottom - r.top == 100);
      CHECK(hitTest(square, {float(50 * sx), float(100 * sy)}, 0));
      CHECK(!hitTest(square, {float(50 * sx), float(50 * sy)}, 0));
      auto circle = square;
      circle.tool = Tool::Circle;
      CHECK(hitTest(circle, {float(50 * sx), float(100 * sy)}, 0));
      CHECK(!hitTest(circle, {float(50 * sx), float(50 * sy)}, 0));
      CHECK(!hitTest(circle, {0, 0}, 0));
    }
  CHECK(hitTest(shape(Tool::Circle, {5, 5}, {5, 5}), {5, 5}, 0));
  auto vertical = bounds(shape(Tool::Square, {0, 0}, {0, -20}));
  CHECK(vertical.left == 0 && vertical.right == 20 && vertical.top == -20 &&
        vertical.bottom == 0);
}
void history() {
  Document d;
  CHECK(!d.undo());
  CHECK(!d.redo());
  CHECK(!d.clear());
  CHECK(d.commit(shape(Tool::Line)));
  CHECK(d.canUndo());
  CHECK(!d.eraseAt({200, 200}, 2));
  CHECK(d.eraseAt({50, 25}, 2));
  CHECK(d.strokes.empty());
  CHECK(d.undo());
  CHECK(d.strokes.size() == 1);
  CHECK(d.redo());
  CHECK(d.strokes.empty());
  CHECK(d.undo());
  CHECK(d.clear());
  CHECK(d.undo());
  CHECK(d.strokes.size() == 1);
  CHECK(d.commit(shape(Tool::Circle)));
  CHECK(!d.canRedo());
  CHECK(d.clear());
  CHECK(d.undo());
  CHECK(d.strokes.size() == 2);
  Document capped;
  for (int i = 0; i < 105; ++i)
    CHECK(capped.commit(shape(Tool::Line)));
  int undos = 0;
  while (capped.undo())
    ++undos;
  CHECK(undos == 100);
  CHECK(capped.strokes.size() == 5);
  int redos = 0;
  while (capped.redo())
    ++redos;
  CHECK(redos == 100);
  CHECK(capped.strokes.size() == 105);
}
void groupedHistory() {
  Document d;
  CHECK(d.commit(shape(Tool::Line, {0, 0}, {10, 0})));
  CHECK(d.commit(shape(Tool::Line, {0, 20}, {10, 20})));
  CHECK(d.commit(shape(Tool::Line, {0, 40}, {10, 40})));
  d.resetHistory();
  const auto original = d.serialize();
  d.beginGroup();
  CHECK(!d.eraseAt({500, 500}, 1));
  CHECK(!d.canUndo());
  CHECK(d.eraseAt({5, 0}, 1));
  CHECK(d.eraseAt({5, 20}, 1));
  d.endGroup();
  CHECK(d.strokes.size() == 1);
  CHECK(d.undo());
  CHECK(d.serialize() == original);
  CHECK(!d.canUndo());
  // An empty gesture preserves the redo stack.
  d.beginGroup();
  CHECK(!d.eraseAt({500, 500}, 1));
  d.endGroup();
  CHECK(d.canRedo());
  CHECK(d.redo());
  CHECK(d.strokes.size() == 1);
  CHECK(d.undo());
  d.beginGroup();
  CHECK(d.canRedo());
  CHECK(d.eraseAt({5, 0}, 1));
  CHECK(!d.canRedo());
  CHECK(d.eraseAt({5, 20}, 1));
  d.endGroup();
  CHECK(d.commit(shape(Tool::Line, {0, 60}, {10, 60})));
  CHECK(d.undo());
  CHECK(d.strokes.size() == 1);
  CHECK(d.undo());
  CHECK(d.serialize() == original);
  // Undo closes an open group; subsequent edits get independent history.
  d.beginGroup();
  CHECK(d.eraseAt({5, 0}, 1));
  CHECK(d.undo());
  CHECK(d.commit(shape(Tool::Line, {0, 60}, {10, 60})));
  CHECK(d.undo());
  CHECK(d.serialize() == original);
  // Loading closes a group and is independently undoable.
  d.beginGroup();
  CHECK(d.eraseAt({5, 0}, 1));
  const auto afterErase = d.serialize();
  CHECK(d.load("BZINK 1\n0\n"));
  CHECK(d.undo());
  CHECK(d.serialize() == afterErase);
  CHECK(d.undo());
  CHECK(d.serialize() == original);
  // Reset ends a gesture and removes both histories.
  d.beginGroup();
  CHECK(d.eraseAt({5, 0}, 1));
  d.resetHistory();
  CHECK(!d.canUndo());
  CHECK(!d.canRedo());
  CHECK(d.eraseAt({5, 20}, 1));
  CHECK(d.undo());
  CHECK(d.serialize() == afterErase);
  // Rejected loads neither mutate ink nor split a pending gesture.
  d.beginGroup();
  CHECK(d.eraseAt({5, 20}, 1));
  CHECK(!d.load("invalid"));
  CHECK(d.eraseAt({5, 40}, 1));
  d.endGroup();
  CHECK(d.undo());
  CHECK(d.serialize() == afterErase);
}
void persistence() {
  Document d;
  for (auto t :
       {Tool::Pencil, Tool::Line, Tool::Circle, Tool::Square, Tool::Rectangle})
    CHECK(d.commit(shape(t, {-123.12345f, 2.5f}, {-99.5f, -18.75f}, 80)));
  const std::string saved = d.serialize();
  Document startup;
  CHECK(startup.load(saved));
  startup.resetHistory();
  CHECK(startup.serialize() == saved);
  CHECK(!startup.canUndo());
  CHECK(!startup.canRedo());
  CHECK(!startup.undo());
  CHECK(startup.clear());
  CHECK(startup.undo());
  startup.resetHistory();
  CHECK(!startup.canRedo());
  CHECK(startup.serialize() == saved);
  Document copy;
  CHECK(copy.load(saved));
  CHECK(copy.serialize() == saved);
  CHECK(copy.undo());
  CHECK(copy.strokes.empty());
  CHECK(copy.redo());
  CHECK(copy.serialize() == saved);
  const char *invalid[] = {"",
                           "BZINK 5\n0",
                           "NOPE 1\n0",
                           "BZINK 1\n-1",
                           "BZINK 1\n20001",
                           "BZINK 1\n0 junk",
                           "BZINK 1\n1\n0 0 1 2\n0 0\n1 1",
                           "BZINK 1\n1\n6 -1 1 2\n0 0\n1 1",
                           "BZINK 1\n1\n6 4294967296 1 2\n0 0\n1 1",
                           "BZINK 1\n1\n6 0 0 2\n0 0\n1 1",
                           "BZINK 1\n1\n6 0 81 2\n0 0\n1 1",
                           "BZINK 1\n1\n6 0 1 1\n0 0",
                           "BZINK 1\n1\n1 0 1 300001",
                           "BZINK 1\n1\n1 0 1 0",
                           "BZINK 1\n1\n1 0 1 -1",
                           "BZINK 1\n1\n6 0 1 2\n0 0",
                           "BZINK 1\n1\n6 0 1 2\n100001 0\n1 1",
                           "BZINK 1\n1\n6 0 1 2\nnan 0\n1 1",
                           "BZINK 1\n1\n6 0 inf 2\n0 0\n1 1",
                           "BZINK 1\n1\n6 0 1 2\n1e99 0\n1 1"};
  for (const auto text : invalid) {
    CHECK(!copy.load(text));
    CHECK(copy.serialize() == saved);
  }
  CHECK(!copy.load(std::string(Document::maxFileBytes + 1, ' ')));
  CHECK(copy.serialize() == saved);
  CHECK(copy.load("BZINK 1\n0\n \t"));
  CHECK(copy.strokes.empty());
  CHECK(copy.undo());
  CHECK(copy.serialize() == saved);
  CHECK(!copy.commit(shape(Tool::Eraser)));
  CHECK(!copy.commit(shape(Tool::Line, {0, 0}, {100001, 0})));
  CHECK(!copy.commit(shape(Tool::Line, {0, 0}, {0, 0},
                           std::numeric_limits<float>::quiet_NaN())));
  Document limits;
  Stroke many{Tool::Pencil, 0xffffffffU, 1,
              std::vector<Point>(Document::maxPoints, {0, 0})};
  CHECK(limits.commit(std::move(many)));
  CHECK(!limits.commit(shape(Tool::Line)));
  CHECK(limits.load(limits.serialize()));
}
void extendedTools() {
  CHECK(isFreehand(Tool::Pencil));
  CHECK(isFreehand(Tool::Highlighter));
  CHECK(isFreehand(Tool::Laser));
  CHECK(!isFreehand(Tool::Arrow));
  Stroke bent{Tool::Highlighter, 0x50ffff00U, 8,
              {{0, 0}, {70, 0}, {70, 80}, {-50, 80}, {0, 0}}};
  const auto r = bounds(bent);
  CHECK(r.left == -50 && r.right == 70 && r.top == 0 && r.bottom == 80);
  CHECK(hitTest(bent, {70, 20}, 1));
  CHECK(!hitTest(bent, {200, 20}, 1));
  Stroke corner{Tool::Pencil, 0xff000000U, 1,
                {{0, 0}, {20, 0}, {20, 20}}};
  // The rounded corner passes through (17.5, 2.5), away from the raw polyline.
  CHECK(hitTest(corner, {17.5f, 2.5f}, 0));
  CHECK(!hitTest(corner, {20, 0}, 0));
  auto arrow = shape(Tool::Arrow, {0, 0}, {100, 0}, 4);
  const auto head = arrowHead(arrow);
  CHECK(head.tip.x == 100 && head.tip.y == 0);
  CHECK(head.left.y > 0 && head.right.y < 0);
  CHECK(hitTest(arrow, head.left, 0));
  CHECK(hitTest(arrow, midpoint(head.tip, head.right), 0));
  CHECK(!hitTest(arrow, {90, 20}, 0));
  const auto arrowBounds = bounds(arrow);
  CHECK(arrowBounds.top <= head.right.y && arrowBounds.bottom >= head.left.y);
  CHECK(hitTest(shape(Tool::Arrow, {2, 2}, {2, 2}), {2, 2}, 0));

  Document d;
  CHECK(d.commit(bent));
  CHECK(d.commit(arrow));
  CHECK(d.commit({Tool::Highlighter, 0x30ffffffU, 12, {{4, 4}}}));
  const auto text = d.serialize();
  CHECK(text.find("BZINK 2\n") == 0);
  Document copy;
  CHECK(copy.load(text));
  CHECK(copy.serialize() == text);
  CHECK(copy.strokes.front().color == 0x50ffff00U);
  CHECK(!copy.commit(shape(Tool::Laser)));
  CHECK(!copy.commit({Tool::Arrow, 0xffffffffU, 4, {{1, 1}}}));
  CHECK(!copy.load("BZINK 1\n1\n11 4294967295 4 1\n1 1\n"));
  CHECK(!copy.load("BZINK 1\n1\n12 4294967295 4 2\n1 1\n2 2\n"));
  CHECK(!copy.load("BZINK 2\n1\n13 4294967295 4 2\n1 1\n2 2\n"));
  CHECK(copy.serialize() == text);
  CHECK(copy.load("BZINK 1\n1\n1 4294967295 4 1\n1 1\n"));
  CHECK(copy.serialize().find("BZINK 1\n") == 0);
  CHECK(copy.load("BZINK 2\n0\n"));
  CHECK(copy.strokes.empty());
}
void boundedHistoryMemory() {
  Document d;
  CHECK(d.commit({Tool::Pencil, 0xffffffffU, 1,
                  std::vector<Point>(280000, {0, 0})}));
  d.resetHistory();
  for (int i = 0; i < 40; ++i)
    CHECK(d.commit(shape(Tool::Line, {0, float(i)}, {1, float(i)})));
  int undos = 0;
  while (d.undo())
    ++undos;
  CHECK(undos >= 5 && undos < 40);
  CHECK(d.strokes.front().points.size() == 280000);
  int redos = 0;
  while (d.redo())
    ++redos;
  CHECK(redos == undos);
  CHECK(d.strokes.size() == 41);
}
void cachedEraserBounds() {
  Document d;
  CHECK(d.commit(shape(Tool::Line, {0, 0}, {10, 0})));
  CHECK(!d.eraseAt({100, 100}, 1)); // Build the bounds cache.
  CHECK(d.commit(shape(Tool::Line, {0, 30}, {10, 30})));
  CHECK(d.eraseAt({5, 30}, 0)); // A commit extends a live cache.
  CHECK(d.undo());
  CHECK(d.eraseAt({5, 0}, 0)); // Undo invalidates bounds before a new gesture.
  CHECK(d.strokes.size() == 1);
  CHECK(hitTest(d.strokes.front(), {5, 30}, 0));
  CHECK(d.load("BZINK 1\n1\n6 4294967295 2 2\n0 80\n10 80\n"));
  CHECK(!d.eraseAt({5, 30}, 0));
  CHECK(d.eraseAt({5, 80}, 0));
  CHECK(d.undo());
  CHECK(d.redo());
  CHECK(d.strokes.empty());
  CHECK(d.commit(shape(Tool::Line, {0, 100}, {10, 100})));
  CHECK(!d.eraseAt({5, 30}, 0));
  d.strokes.front().points = {{0, 130}, {10, 130}};
  d.invalidateBounds();
  CHECK(d.eraseAt({5, 130}, 0));
}
void pressureAndAtomicEdits() {
  CHECK((Point{1, 2}.pressure == 1.f));
  Stroke pressure{Tool::Pencil, 0x60123456U, 20,
                  {{0, 0, .15f}, {20, 10, .6f}, {40, 0, 1.f}}};
  CHECK(effectiveWidth(pressure, pressure.points.front()) == 3.f);
  Document d;
  CHECK(d.commit(pressure));
  CHECK(d.serialize().find("BZINK 3\n") == 0);
  const auto saved = d.serialize();
  Document copy;
  CHECK(copy.load(saved));
  CHECK(copy.serialize() == saved);
  CHECK(copy.strokes.front().points[1].pressure == .6f);
  CHECK(copy.load("BZINK 2\n1\n11 1611805782 20 2\n0 0\n20 20\n"));
  CHECK(copy.strokes.front().points.front().pressure == 1.f);
  const auto legacy = copy.serialize();
  for (const char *bad : {
        "BZINK 3\n1\n1 0 20 1\n0 0 0.1\n",
        "BZINK 3\n1\n1 0 20 1\n0 0 1.1\n",
        "BZINK 3\n1\n1 0 20 1\n0 0 nan\n",
        "BZINK 3\n1\n1 0 20 1\n0 0\n",
        "BZINK 2\n1\n15 0 20 2\n0 0\n20 20\n",
        "BZINK 3\n1\n14 0 20 1\n0 0 1\n"}) {
    CHECK(!copy.load(bad));
    CHECK(copy.serialize() == legacy);
  }
  CHECK(!d.commit({Tool::Pencil, 0xffffffffU, 5, {{0, 0, .1f}}}));
  CHECK(!d.commit(shape(Tool::Lasso)));
  CHECK(hitTest({Tool::Pencil, 0xffffffffU, 40, {{0, 0, .15f}}}, {2, 0}, 0));
  CHECK(!hitTest({Tool::Pencil, 0xffffffffU, 40, {{0, 0, .15f}}}, {4, 0}, 0));
  d.resetHistory();
  CHECK(d.append({shape(Tool::Line), shape(Tool::Polyline)}));
  CHECK(d.strokes.size() == 3);
  CHECK(d.undo());
  CHECK(d.serialize() == saved);
  CHECK(!d.canUndo());
  CHECK(d.redo());
  const auto appended = d.serialize();
  CHECK(d.replace({shape(Tool::Arrow)}));
  CHECK(d.strokes.size() == 1);
  CHECK(d.undo());
  CHECK(d.serialize() == appended);
  d.resetHistory();
  auto invalid = shape(Tool::Line);
  invalid.points[0].pressure = .05f;
  CHECK(!d.replace({invalid}));
  CHECK(!d.append({shape(Tool::Line), invalid}));
  CHECK(!d.append({}));
  CHECK(!d.canUndo());
  CHECK(d.serialize() == appended);
  CHECK(d.replace({}));
  CHECK(d.strokes.empty());
  CHECK(d.undo());
  CHECK(d.serialize() == appended);
  Stroke large{Tool::Polyline, 0xffffffffU, 1,
                std::vector<Point>(Document::maxPoints, {0, 0})};
  CHECK(!d.replace({large, shape(Tool::Line)}));
  CHECK(!d.append({large}));
  CHECK(d.serialize() == appended);
}
int main() {
  geometry();
  history();
  groupedHistory();
  persistence();
  extendedTools();
  boundedHistoryMemory();
  cachedEraserBounds();
  pressureAndAtomicEdits();
  std::cout << "All annotation core tests passed.\n";
}
