#include <windows.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <locale>
#include <cctype>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <map>
#include "board_types.h"

static std::string WideToUtf8(const std::wstring& ws) {
    if (ws.empty()) return std::string();
    int sz = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), nullptr, 0, nullptr, nullptr);
    std::string out;
    out.resize(sz);
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), out.data(), sz, nullptr, nullptr);
    return out;
}

static void JsonEscapeAppend(std::string& out, const std::string& s) {
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[7];
                _snprintf_s(buf, _TRUNCATE, "\\u%04X", (unsigned int)c);
                out += buf;
            } else {
                out.push_back((char)c);
            }
        }
    }
}

static std::string JsonString(const std::wstring& ws) {
    std::string u8 = WideToUtf8(ws);
    std::string out; out.reserve(u8.size() + 2);
    out.push_back('"');
    JsonEscapeAppend(out, u8);
    out.push_back('"');
    return out;
}

static std::string f2(float v) {
    std::ostringstream oss; oss.imbue(std::locale::classic());
    oss.setf(std::ios::fixed); oss << std::setprecision(3) << v;
    return oss.str();
}

static std::string i2(int v) {
    std::ostringstream oss; oss.imbue(std::locale::classic());
    oss << v; return oss.str();
}

static void AppendPoint(std::string& out, float x, float y) {
    out += "{\"x\":"; out += f2(x); out += ",\"y\":"; out += f2(y); out += "}";
}

bool SaveSceneToFile(const wchar_t* path,
    const std::vector<Token>& tokens,
    const std::vector<Wall>& walls,
    const std::vector<Door>& doors,
    const std::vector<Location>& locations,
    int gridSize,
    bool gridVisible,
    float bgScale,
    int bgOffsetX,
    int bgOffsetY,
    const std::wstring& bgImagePath)
{
    if (!path) return false;

    std::string json;
    json.reserve(4096);
    json += "{\n";

    // background
    json += "  \"background\": {\n";
    json += "    \"image\": "; json += JsonString(bgImagePath); json += ",\n";
    json += "    \"scale\": "; json += f2(bgScale); json += ",\n";
    json += "    \"offset\": {\"x\": "; json += i2(bgOffsetX); json += ", \"y\": "; json += i2(bgOffsetY); json += "}\n";
    json += "  },\n";

    // grid
    json += "  \"grid\": {\n";
    json += "    \"size\": "; json += i2(gridSize); json += ",\n";
    json += "    \"visible\": "; json += (gridVisible ? "true" : "false"); json += "\n";
    json += "  },\n";

    // tokens
    json += "  \"tokens\": [\n";
    for (size_t i = 0; i < tokens.size(); ++i) {
        const Token& t = tokens[i];
        int rr = GetRValue(t.color);
        int gg = GetGValue(t.color);
        int bb = GetBValue(t.color);
        json += "    {\n";
        json += "      \"label\": "; json += JsonString(t.label); json += ",\n";
        json += "      \"pos\": "; AppendPoint(json, t.pos.x, t.pos.y); json += ",\n";
        json += "      \"r\": "; json += i2(t.r); json += ",\n";
        json += "      \"color\": { \"r\": "; json += i2(rr); json += ", \"g\": "; json += i2(gg); json += ", \"b\": "; json += i2(bb); json += " },\n";
        json += "      \"image\": "; json += JsonString(t.imgPath); json += ",\n";
        json += "      \"visible\": "; json += (t.visible ? "true" : "false"); json += ",\n";
        json += "      \"los\": "; json += f2(t.losRange); json += ",\n";
        json += "      \"isEnemy\": "; json += (t.isEnemy ? "true" : "false"); json += "\n";
        json += "    }";
        if (i + 1 < tokens.size()) json += ",";
        json += "\n";
    }
    json += "  ],\n";

    // walls
    json += "  \"walls\": [\n";
    for (size_t i = 0; i < walls.size(); ++i) {
        const Wall& w = walls[i];
        json += "    { \"pts\": [";
        for (size_t j = 0; j < w.pts.size(); ++j) {
            AppendPoint(json, w.pts[j].x, w.pts[j].y);
            if (j + 1 < w.pts.size()) json += ", ";
        }
        json += "] }";
        if (i + 1 < walls.size()) json += ",";
        json += "\n";
    }
    json += "  ],\n";

    // doors
    json += "  \"doors\": [\n";
    for (size_t i = 0; i < doors.size(); ++i) {
        const Door& d = doors[i];
        json += "    { \"a\": "; AppendPoint(json, d.a.x, d.a.y); json += ", ";
        json += "\"b\": "; AppendPoint(json, d.b.x, d.b.y); json += ", ";
        json += "\"visible\": "; json += (d.visible ? "true" : "false");
        json += " }";
        if (i + 1 < doors.size()) json += ",";
        json += "\n";
    }
    json += "  ],\n";

    // locations (array of objects with name, map, pos, visible)
    json += "  \"locations\": [\n";
    for (size_t i = 0; i < locations.size(); ++i) {
        const Location& loc = locations[i];
        json += "    {\n";
        json += "      \"name\": "; json += JsonString(loc.name); json += ",\n";
        json += "      \"map\": ";  json += JsonString(loc.mapPath); json += ",\n";
        json += "      \"pos\": ";  AppendPoint(json, loc.pos.x, loc.pos.y); json += ",\n";
        json += "      \"visible\": "; json += (loc.visible ? "true" : "false"); json += "\n";
        json += "    }";
        if (i + 1 < locations.size()) json += ",";
        json += "\n";
    }
    json += "  ]\n";

    json += "}\n";

    // Write as UTF-8 with BOM for easy viewing
    std::ofstream ofs(path, std::ios::binary);
    if (!ofs.is_open()) return false;
    const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
    ofs.write(reinterpret_cast<const char*>(bom), 3);
    ofs.write(json.data(), (std::streamsize)json.size());
    ofs.close();
    return true;
}

// ---- Minimal JSON reader for our own save format ----
namespace minijson {
    struct Val {
        enum Type { Null, Bool, Num, Str, Obj, Arr } t = Null;
        bool b = false; double n = 0.0; std::string s; std::map<std::string, Val> o; std::vector<Val> a;
        bool is(Type tt) const { return t == tt; }
        const Val* get(const char* k) const { auto it = o.find(k); return it == o.end() ? nullptr : &it->second; }
    };

    struct Parser {
        const std::string& in; size_t i = 0; Parser(const std::string& s): in(s) {}
        void ws() { while (i < in.size()) { char c = in[i]; if (c==' '||c=='\t'||c=='\n'||c=='\r') ++i; else break; } }
        bool eat(char c){ ws(); if (i<in.size() && in[i]==c){ ++i; return true; } return false; }
        bool ahead(char c){ ws(); return i<in.size() && in[i]==c; }
        bool match(const char* lit){ ws(); size_t j=0, k=i; while (lit[j]){ if (k>=in.size()||in[k]!=lit[j]) return false; ++j; ++k; } i=k; return true; }
        bool hex4(unsigned& out){ out=0; for(int k=0;k<4;++k){ if(i>=in.size()) return false; unsigned v; char c=in[i++]; if(c>='0'&&c<='9') v=c-'0'; else if(c>='a'&&c<='f') v=10+c-'a'; else if(c>='A'&&c<='F') v=10+c-'A'; else return false; out=(out<<4)|v; } return true; }
        static void append_utf8(std::string& dst, unsigned cp){ if (cp<=0x7F) dst.push_back((char)cp); else if (cp<=0x7FF) { dst.push_back((char)(0xC0|(cp>>6))); dst.push_back((char)(0x80|(cp&0x3F))); } else if (cp<=0xFFFF) { dst.push_back((char)(0xE0|(cp>>12))); dst.push_back((char)(0x80|((cp>>6)&0x3F))); dst.push_back((char)(0x80|(cp&0x3F))); } else { dst.push_back((char)(0xF0|(cp>>18))); dst.push_back((char)(0x80|((cp>>12)&0x3F))); dst.push_back((char)(0x80|((cp>>6)&0x3F))); dst.push_back((char)(0x80|(cp&0x3F))); } }
        bool str(std::string& out){ ws(); if (i>=in.size()||in[i]!='"') return false; ++i; out.clear(); while(i<in.size()){ char c=in[i++]; if(c=='"') return true; if(c=='\\'){ if(i>=in.size()) return false; char e=in[i++]; switch(e){ case '"': out.push_back('"'); break; case '\\': out.push_back('\\'); break; case '/': out.push_back('/'); break; case 'b': out.push_back('\b'); break; case 'f': out.push_back('\f'); break; case 'n': out.push_back('\n'); break; case 'r': out.push_back('\r'); break; case 't': out.push_back('\t'); break; case 'u': { unsigned u1; if(!hex4(u1)) return false; if (u1>=0xD800 && u1<=0xDBFF) { // surrogate pair
                                if (i+2 >= in.size() || in[i] != '\\' || in[i+1] != 'u') return false; i+=2; unsigned u2; if(!hex4(u2)) return false; unsigned cp = 0x10000 + (((u1-0xD800)<<10) | (u2-0xDC00)); append_utf8(out, cp);
                            } else { append_utf8(out, u1); } break; }
                        default: return false; } } else { out.push_back(c); } }
            return false; }
        bool num(double& out){ ws(); size_t k=i; if (i<in.size()&&(in[i]=='-'||in[i]=='+')) ++i; bool any=false; while(i<in.size()&&isdigit((unsigned char)in[i])){ ++i; any=true; } if(i<in.size()&&in[i]=='.'){ ++i; while(i<in.size()&&isdigit((unsigned char)in[i])){ ++i; any=true; } } if(i<in.size()&&(in[i]=='e'||in[i]=='E')){ ++i; if(i<in.size()&&(in[i]=='+'||in[i]=='-')) ++i; while(i<in.size()&&isdigit((unsigned char)in[i])){ ++i; any=true; } } if(!any) return false; out = atof(in.c_str()+k); return true; }
        bool val(Val& v){ ws(); if (i>=in.size()) return false; char c=in[i]; if(c=='{') return obj(v); if(c=='[') return arr(v); if(c=='"'){ v.t=Val::Str; return str(v.s); } if(c=='t'&&match("true")){ v.t=Val::Bool; v.b=true; return true; } if(c=='f'&&match("false")){ v.t=Val::Bool; v.b=false; return true; } if(c=='n'&&match("null")){ v.t=Val::Null; return true; } double d; if(num(d)){ v.t=Val::Num; v.n=d; return true; } return false; }
        bool obj(Val& v){ if(!eat('{')) return false; v=Val(); v.t=Val::Obj; ws(); if(eat('}')) return true; while(true){ std::string k; if(!str(k)) return false; if(!eat(':')) return false; Val x; if(!val(x)) return false; v.o.emplace(std::move(k), std::move(x)); if(eat('}')) return true; if(!eat(',')) return false; }
        }
        bool arr(Val& v){ if(!eat('[')) return false; v=Val(); v.t=Val::Arr; ws(); if(eat(']')) return true; while(true){ Val x; if(!val(x)) return false; v.a.emplace_back(std::move(x)); if(eat(']')) return true; if(!eat(',')) return false; }
        }
    };
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring ws; ws.resize(sz);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), ws.data(), sz);
    return ws;
}

static bool ReadAllUtf8(const wchar_t* path, std::string& out) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream ss; ss << ifs.rdbuf();
    out = ss.str();
    // Strip UTF-8 BOM if present
    if (out.size() >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF) {
        out.erase(0,3);
    }
    return true;
}

bool LoadSceneFromFile(const wchar_t* path,
    std::vector<Token>& tokens,
    std::vector<Wall>& walls,
    std::vector<Door>& doors,
    std::vector<Location>& locations,
    int& gridSize,
    bool& gridVisible,
    float& bgScale,
    int& bgOffsetX,
    int& bgOffsetY,
    std::wstring& bgImagePath)
{
    std::string text; if (!ReadAllUtf8(path, text)) return false;
    minijson::Parser p(text);
    minijson::Val root; if (!p.val(root) || !root.is(minijson::Val::Obj)) return false;

    // background
    if (const auto* bg = root.get("background")) {
        if (const auto* img = bg->get("image")) if (img->is(minijson::Val::Str)) bgImagePath = Utf8ToWide(img->s);
        if (const auto* sc = bg->get("scale")) if (sc->is(minijson::Val::Num)) bgScale = (float)sc->n;
        if (const auto* off = bg->get("offset")) if (off->is(minijson::Val::Obj)) {
            if (const auto* ox = off->get("x")) if (ox->is(minijson::Val::Num)) bgOffsetX = (int)ox->n;
            if (const auto* oy = off->get("y")) if (oy->is(minijson::Val::Num)) bgOffsetY = (int)oy->n;
        }
    }

    // grid
    if (const auto* gr = root.get("grid")) {
        if (const auto* sz = gr->get("size")) if (sz->is(minijson::Val::Num)) gridSize = (int)sz->n;
        if (const auto* vis = gr->get("visible")) if (vis->is(minijson::Val::Bool)) gridVisible = vis->b;
    }

    // Helper: backward-compatible label-based enemy inference
    auto LabelImpliesEnemy = [](const std::wstring& label) -> bool {
        if (label.empty()) return false;
        const wchar_t* p = label.c_str();
        while (*p == L' ' || *p == L'\t') ++p; // skip leading spaces
        std::wstring first;
        while (*p && !iswspace(*p)) { first.push_back(*p); ++p; }
        for (auto& ch : first) ch = (wchar_t)towlower(ch);
        return (first == L"enemy" || first == L"npc");
    };

    // tokens
    tokens.clear();
    if (const auto* toks = root.get("tokens")) if (toks->is(minijson::Val::Arr)) {
        for (const auto& v : toks->a) if (v.is(minijson::Val::Obj)) {
            Token t{}; t.img = nullptr; t.imgPath.clear(); t.label.clear(); t.color = RGB(200,200,200); t.r = 24; t.pos = {0,0}; t.losRange = 600.0f; t.visible = true; t.isEnemy = false;
            if (const auto* lab = v.get("label")) if (lab->is(minijson::Val::Str)) t.label = Utf8ToWide(lab->s);
            if (const auto* pos = v.get("pos")) if (pos->is(minijson::Val::Obj)) {
                if (const auto* x = pos->get("x")) if (x->is(minijson::Val::Num)) t.pos.x = (float)x->n;
                if (const auto* y = pos->get("y")) if (y->is(minijson::Val::Num)) t.pos.y = (float)y->n;
            }
            if (const auto* rr = v.get("r")) if (rr->is(minijson::Val::Num)) t.r = (int)rr->n;
            if (const auto* col = v.get("color")) if (col->is(minijson::Val::Obj)) {
                int r=255,g=255,b=255;
                if (const auto* cr = col->get("r")) if (cr->is(minijson::Val::Num)) r = (int)cr->n;
                if (const auto* cg = col->get("g")) if (cg->is(minijson::Val::Num)) g = (int)cg->n;
                if (const auto* cb = col->get("b")) if (cb->is(minijson::Val::Num)) b = (int)cb->n;
                t.color = RGB(r,g,b);
            }
            if (const auto* im = v.get("image")) if (im->is(minijson::Val::Str)) t.imgPath = Utf8ToWide(im->s);
            if (const auto* vis = v.get("visible")) if (vis->is(minijson::Val::Bool)) t.visible = vis->b;
            if (const auto* ls = v.get("los")) if (ls->is(minijson::Val::Num)) t.losRange = (float)ls->n;
            if (const auto* ie = v.get("isEnemy")) { if (ie->is(minijson::Val::Bool)) t.isEnemy = ie->b; }
            else { t.isEnemy = LabelImpliesEnemy(t.label); }
            tokens.push_back(std::move(t));
        }
    }

    // walls
    walls.clear();
    if (const auto* wv = root.get("walls")) if (wv->is(minijson::Val::Arr)) {
        for (const auto& it : wv->a) if (it.is(minijson::Val::Obj)) {
            Wall w{};
            if (const auto* pts = it.get("pts")) if (pts->is(minijson::Val::Arr)) {
                for (const auto& ptv : pts->a) if (ptv.is(minijson::Val::Obj)) {
                    POINTF p{};
                    if (const auto* x = ptv.get("x")) if (x->is(minijson::Val::Num)) p.x = (float)x->n;
                    if (const auto* y = ptv.get("y")) if (y->is(minijson::Val::Num)) p.y = (float)y->n;
                    w.pts.push_back(p);
                }
            }
            walls.push_back(std::move(w));
        }
    }

    // doors
    doors.clear();
    if (const auto* dv = root.get("doors")) if (dv->is(minijson::Val::Arr)) {
        for (const auto& it : dv->a) if (it.is(minijson::Val::Obj)) {
            Door d{}; d.visible = true; d.a = {0,0}; d.b = {0,0};
            if (const auto* a = it.get("a")) if (a->is(minijson::Val::Obj)) {
                if (const auto* x = a->get("x")) if (x->is(minijson::Val::Num)) d.a.x = (float)x->n;
                if (const auto* y = a->get("y")) if (y->is(minijson::Val::Num)) d.a.y = (float)y->n;
            }
            if (const auto* b = it.get("b")) if (b->is(minijson::Val::Obj)) {
                if (const auto* x = b->get("x")) if (x->is(minijson::Val::Num)) d.b.x = (float)x->n;
                if (const auto* y = b->get("y")) if (y->is(minijson::Val::Num)) d.b.y = (float)y->n;
            }
            if (const auto* vis = it.get("visible")) if (vis->is(minijson::Val::Bool)) d.visible = vis->b;
            doors.push_back(std::move(d));
        }
    }

    // locations (support new object form and legacy {x,y} form)
    locations.clear();
    if (const auto* lv = root.get("locations")) if (lv->is(minijson::Val::Arr)) {
        for (const auto& it : lv->a) if (it.is(minijson::Val::Obj)) {
            Location loc{}; loc.name.clear(); loc.mapPath.clear(); loc.pos = {0,0}; loc.visible = true;
            // New form: { name: string, map: string, pos: {x,y} }
            if (const auto* nm = it.get("name")) if (nm->is(minijson::Val::Str)) loc.name = Utf8ToWide(nm->s);
            if (const auto* mp = it.get("map")) if (mp->is(minijson::Val::Str)) loc.mapPath = Utf8ToWide(mp->s);
            if (const auto* ps = it.get("pos")) if (ps->is(minijson::Val::Obj)) {
                if (const auto* x = ps->get("x")) if (x->is(minijson::Val::Num)) loc.pos.x = (float)x->n;
                if (const auto* y = ps->get("y")) if (y->is(minijson::Val::Num)) loc.pos.y = (float)y->n;
            }
            if (const auto* vs = it.get("visible")) if (vs->is(minijson::Val::Bool)) loc.visible = vs->b;
            // Legacy form: { x: number, y: number }
            if (it.get("pos") == nullptr) {
                if (const auto* vx = it.get("x")) if (vx->is(minijson::Val::Num)) loc.pos.x = (float)vx->n;
                if (const auto* vy = it.get("y")) if (vy->is(minijson::Val::Num)) loc.pos.y = (float)vy->n;
            }
            // Fallback default name if empty
            if (loc.name.empty()) {
                if (!loc.mapPath.empty()) {
                    const wchar_t* p = loc.mapPath.c_str(); const wchar_t* lastSlash = wcsrchr(p, L'\\');
                    const wchar_t* base = lastSlash ? lastSlash + 1 : p; const wchar_t* dot = wcsrchr(base, L'.');
                    if (dot && dot > base) loc.name.assign(base, dot - base); else loc.name = base;
                } else {
                    loc.name = L"Location"; // generic default
                }
            }
            locations.push_back(std::move(loc));
        }
    }

    return true;
}
