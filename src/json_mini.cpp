/* json_mini.cpp — see json_mini.h */
#include "json_mini.h"

#include <cstdio>
#include <cstdlib>

namespace json {

const Value *Value::get(const std::string &key) const {
  if (kind != Object) return nullptr;
  for (const auto &f : fields)
    if (f.first == key) return &f.second;
  return nullptr;
}

Value *Value::get(const std::string &key) {
  if (kind != Object) return nullptr;
  for (auto &f : fields)
    if (f.first == key) return &f.second;
  return nullptr;
}

Value &Value::at(const std::string &key) {
  if (kind != Object) *this = object();
  if (Value *v = get(key)) return *v;
  fields.emplace_back(key, Value());
  return fields.back().second;
}

void Value::remove(const std::string &key) {
  for (size_t k = 0; k < fields.size(); k++)
    if (fields[k].first == key) {
      fields.erase(fields.begin() + (long)k);
      return;
    }
}

std::string Value::text(const std::string &key) const {
  const Value *v = get(key);
  return v && v->kind == String ? v->s : std::string();
}

bool Value::flag(const std::string &key) const {
  const Value *v = get(key);
  return v && v->kind == Bool && v->b;
}

namespace {

struct Reader {
  const std::string &t;
  size_t p = 0;
  std::string err;
  int depth = 0;

  void space() {
    while (p < t.size() && (t[p] == ' ' || t[p] == '\t' || t[p] == '\n' || t[p] == '\r')) p++;
  }
  bool fail(const char *what) {
    if (err.empty()) err = std::string(what) + " at byte " + std::to_string(p);
    return false;
  }
  static void utf8(unsigned cp, std::string &out) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) out += (char)(0xC0 | (cp >> 6)), out += (char)(0x80 | (cp & 0x3F));
    else if (cp < 0x10000) out += (char)(0xE0 | (cp >> 12)), out += (char)(0x80 | ((cp >> 6) & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
    else
      out += (char)(0xF0 | (cp >> 18)), out += (char)(0x80 | ((cp >> 12) & 0x3F)), out += (char)(0x80 | ((cp >> 6) & 0x3F)),
          out += (char)(0x80 | (cp & 0x3F));
  }
  bool hex4(unsigned &cp) {
    if (p + 4 > t.size()) return fail("short \\u escape");
    cp = 0;
    for (int k = 0; k < 4; k++) {
      const char c = t[p++];
      cp <<= 4;
      if (c >= '0' && c <= '9') cp |= (unsigned)(c - '0');
      else if (c >= 'a' && c <= 'f') cp |= (unsigned)(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') cp |= (unsigned)(c - 'A' + 10);
      else return fail("bad \\u escape");
    }
    return true;
  }
  bool string(std::string &out) {
    if (p >= t.size() || t[p] != '"') return fail("expected a string");
    p++;
    out.clear();
    while (p < t.size()) {
      const char c = t[p++];
      if (c == '"') return true;
      if ((unsigned char)c < 0x20) return fail("control character in a string");
      if (c != '\\') {
        out += c;
        continue;
      }
      if (p >= t.size()) break;
      const char e = t[p++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          unsigned cp = 0;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= t.size() && t[p] == '\\' && t[p + 1] == 'u') {   /* a surrogate pair */
            p += 2;
            unsigned lo = 0;
            if (!hex4(lo)) return false;
            if (lo >= 0xDC00 && lo < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            else utf8(0xFFFD, out), cp = lo;
          }
          if (cp >= 0xD800 && cp < 0xE000) cp = 0xFFFD;
          utf8(cp, out);
          break;
        }
        default: return fail("bad escape");
      }
    }
    return fail("unterminated string");
  }
  bool value(Value &v) {
    if (++depth > 200) return fail("too deep");
    space();
    if (p >= t.size()) return fail("unexpected end");
    const char c = t[p];
    bool ok = true;
    if (c == '{') {
      v = Value::object();
      p++;
      space();
      if (p < t.size() && t[p] == '}') p++;
      else
        for (;;) {
          space();
          std::string k;
          if (!string(k)) return false;
          space();
          if (p >= t.size() || t[p] != ':') return fail("expected ':'");
          p++;
          Value x;
          if (!value(x)) return false;
          v.fields.emplace_back(std::move(k), std::move(x));
          space();
          if (p < t.size() && t[p] == ',') {
            p++;
            continue;
          }
          if (p < t.size() && t[p] == '}') {
            p++;
            break;
          }
          return fail("expected ',' or '}'");
        }
    } else if (c == '[') {
      v = Value::array();
      p++;
      space();
      if (p < t.size() && t[p] == ']') p++;
      else
        for (;;) {
          Value x;
          if (!value(x)) return false;
          v.items.push_back(std::move(x));
          space();
          if (p < t.size() && t[p] == ',') {
            p++;
            continue;
          }
          if (p < t.size() && t[p] == ']') {
            p++;
            break;
          }
          return fail("expected ',' or ']'");
        }
    } else if (c == '"') {
      v.kind = Value::String;
      ok = string(v.s);
    } else if (t.compare(p, 4, "true") == 0) {
      v = Value::boolean(true), p += 4;
    } else if (t.compare(p, 5, "false") == 0) {
      v = Value::boolean(false), p += 5;
    } else if (t.compare(p, 4, "null") == 0) {
      v = Value(), p += 4;
    } else if (c == '-' || (c >= '0' && c <= '9')) {
      const size_t b = p;
      p++;
      while (p < t.size() && ((t[p] >= '0' && t[p] <= '9') || t[p] == '.' || t[p] == 'e' || t[p] == 'E' || t[p] == '+' || t[p] == '-')) p++;
      v.kind = Value::Number, v.s = t.substr(b, p - b);
      char *end = nullptr;
      std::strtod(v.s.c_str(), &end);
      if (!end || *end) return fail("bad number");
    } else {
      return fail("unexpected character");
    }
    depth--;
    return ok;
  }
};

void quote(const std::string &s, std::string &out) {
  out += '"';
  for (const char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      default:
        if ((unsigned char)c < 0x20) {
          char b[8];
          std::snprintf(b, sizeof b, "\\u%04x", (unsigned)(unsigned char)c);
          out += b;
        } else {
          out += c;
        }
    }
  }
  out += '"';
}

void emit(const Value &v, int indent, int level, std::string &out) {
  auto newline = [&](int lv) {
    if (indent <= 0) return;
    out += '\n';
    out.append((size_t)(indent * lv), ' ');
  };
  switch (v.kind) {
    case Value::Null: out += "null"; break;
    case Value::Bool: out += v.b ? "true" : "false"; break;
    case Value::Number: out += v.s.empty() ? "0" : v.s; break;
    case Value::String: quote(v.s, out); break;
    case Value::Array:
      if (v.items.empty()) {
        out += "[]";
        break;
      }
      out += '[';
      for (size_t k = 0; k < v.items.size(); k++) {
        if (k) out += ',';
        newline(level + 1);
        emit(v.items[k], indent, level + 1, out);
      }
      newline(level);
      out += ']';
      break;
    case Value::Object:
      if (v.fields.empty()) {
        out += "{}";
        break;
      }
      out += '{';
      for (size_t k = 0; k < v.fields.size(); k++) {
        if (k) out += ',';
        newline(level + 1);
        quote(v.fields[k].first, out);
        out += indent > 0 ? ": " : ":";
        emit(v.fields[k].second, indent, level + 1, out);
      }
      newline(level);
      out += '}';
      break;
  }
}

}  // namespace

bool parse(const std::string &text, Value &out, std::string *err) {
  Reader r{text};
  /* a UTF-8 byte order mark is let through */
  if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) r.p = 3;
  Value v;
  bool ok = r.value(v);
  if (ok) {
    r.space();
    if (r.p != text.size()) ok = r.fail("text after the document");
  }
  if (!ok) {
    if (err) *err = r.err;
    return false;
  }
  out = std::move(v);
  return true;
}

std::string write(const Value &v, int indent) {
  std::string out;
  emit(v, indent, 0, out);
  return out;
}

}  // namespace json
