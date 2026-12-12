#pragma once
namespace perf03 {
enum Stage {
    entry, sources, mirror, pinyinFile, rows, order, abbrev, indexes, statistics,
    databaseFile, japanese, sqliteOpen, integrity, base, personal,
    themeFile, themeRows, themeParse, themeUnicode, theme,
    sort, readings, digest, ready, query, learning, replay, evidence, answer, count
};
void mark(Stage stage);
}
