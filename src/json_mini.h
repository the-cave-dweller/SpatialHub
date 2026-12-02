/* json_mini.h — (1.98) a small JSON reader and writer for the other stores' files (tiendas.h).

   Heroic keeps each game's settings and its library in JSON, and Faugus Launcher its whole list of games in one file; what
   is changed there has to leave everything else as it was. So the tree keeps the order of the keys and each number as it
   was written, and what is written back is the same document with only the touched values changed (the spacing, not:
   Heroic and Faugus write it indented, and so does this). No library was linked for this: the panel stays light. */
#ifndef ODYSSEY_JSON_MINI_H
#define ODYSSEY_JSON_MINI_H

#include <string>
#include <utility>
#include <vector>

namespace json {

struct Value {
  enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
  bool b = false;
  std::string s;                                       /* the text of a string, or a number as it was written */
  std::vector<Value> items;                            /* an array's */
  std::vector<std::pair<std::string, Value>> fields;   /* an object's, in their order */

  static Value str(const std::string &t) {
    Value v;
    v.kind = String, v.s = t;
    return v;
  }
  static Value boolean(bool x) {
    Value v;
    v.kind = Bool, v.b = x;
    return v;
  }
  static Value object() {
    Value v;
    v.kind = Object;
    return v;
  }
  static Value array() {
    Value v;
    v.kind = Array;
    return v;
  }
  bool isObject() const { return kind == Object; }
  bool isArray() const { return kind == Array; }
  /* an object's field, or nullptr */
  const Value *get(const std::string &key) const;
  Value *get(const std::string &key);
  /* the field, created (null) at the end if it was not there; the value becomes an object if it was not one */
  Value &at(const std::string &key);
  void remove(const std::string &key);
  /* a string field's text ("" if it is not there or is not a string); a bool field (false likewise) */
  std::string text(const std::string &key) const;
  bool flag(const std::string &key) const;
};

/* false (and `err`) if `text` is not a whole JSON document */
bool parse(const std::string &text, Value &out, std::string *err = nullptr);
/* indented with `indent` spaces (0 = in one line) */
std::string write(const Value &v, int indent = 2);

}  // namespace json

#endif
