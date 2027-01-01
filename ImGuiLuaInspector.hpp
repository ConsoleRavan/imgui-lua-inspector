#pragma once

#include <string>
#include <vector>
#include <cstdio>
#include <cstring>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

#include "imgui.h"

namespace ImGuiLua {

struct InspectorConfig {
    int maxDepth = 6;
    bool showFunctions = true;
    bool showUserdata = true;
    bool showMetatables = false;
};

class Inspector {
public:
    explicit Inspector(InspectorConfig cfg = {}) : m_config(cfg) {
        std::memset(m_filterBuf, 0, sizeof(m_filterBuf));
    }

    void Draw(const char* title, lua_State* L, bool* p_open = nullptr) {
        if (!ImGui::Begin(title, p_open)) {
            ImGui::End();
            return;
        }

        if (!L) {
            ImGui::TextDisabled("No active lua_State attached.");
            ImGui::End();
            return;
        }

        DrawHeader(L);
        ImGui::Separator();

        ImGui::InputTextWithHint("##Filter", "Filter globals by key...", m_filterBuf, sizeof(m_filterBuf));
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            std::memset(m_filterBuf, 0, sizeof(m_filterBuf));
        }

        ImGui::Checkbox("Functions", &m_config.showFunctions);
        ImGui::SameLine();
        ImGui::Checkbox("Userdata", &m_config.showUserdata);
        ImGui::SameLine();
        ImGui::Checkbox("Metatables", &m_config.showMetatables);

        ImGui::Separator();

        if (ImGui::BeginChild("LuaGlobalsTree", ImVec2(0, 0), true)) {
            lua_pushglobaltable(L);
            DrawTableContents(L, -1, 0, true);
            lua_pop(L, 1);
        }
        ImGui::EndChild();

        ImGui::End();
    }

private:
    InspectorConfig m_config;
    char m_filterBuf[128]{};

    void DrawHeader(lua_State* L) {
        int kb = lua_gc(L, LUA_GCCOUNT, 0);
        int rem = lua_gc(L, LUA_GCCOUNTB, 0);
        float totalKb = static_cast<float>(kb) + (static_cast<float>(rem) / 1024.0f);

        ImGui::Text("Lua VM Memory: %.2f KB | Stack Top: %d", totalKb, lua_gettop(L));
        ImGui::SameLine();
        if (ImGui::SmallButton("Force GC")) {
            lua_gc(L, LUA_GCCOLLECT, 0);
        }
    }

    bool PassesFilter(const std::string& key) const {
        if (m_filterBuf[0] == '\0') return true;
        return key.find(m_filterBuf) != std::string::npos;
    }

    std::string FormatKey(lua_State* L, int idx) {
        int t = lua_type(L, idx);
        if (t == LUA_TSTRING) {
            return lua_tostring(L, idx);
        } else if (t == LUA_TNUMBER) {
            char buf[64];
            if (lua_isinteger(L, idx)) {
                std::snprintf(buf, sizeof(buf), "[%lld]", static_cast<long long>(lua_tointeger(L, idx)));
            } else {
                std::snprintf(buf, sizeof(buf), "[%.4g]", lua_tonumber(L, idx));
            }
            return buf;
        }
        char buf[64];
        std::snprintf(buf, sizeof(buf), "[%s:%p]", lua_typename(L, t), lua_topointer(L, idx));
        return buf;
    }

    void DrawTableContents(lua_State* L, int tableIdx, int depth, bool applyFilter) {
        if (depth >= m_config.maxDepth) {
            ImGui::TextDisabled("... (max depth reached)");
            return;
        }

        int absTable = lua_absindex(L, tableIdx);
        lua_pushnil(L);

        while (lua_next(L, absTable) != 0) {
            std::string key = FormatKey(L, -2);
            int valType = lua_type(L, -1);

            bool shouldShow = true;
            if (applyFilter && !PassesFilter(key)) shouldShow = false;
            if (valType == LUA_TFUNCTION && !m_config.showFunctions) shouldShow = false;
            if ((valType == LUA_TUSERDATA || valType == LUA_TLIGHTUSERDATA) && !m_config.showUserdata) shouldShow = false;

            if (shouldShow) {
                DrawValueNode(L, key, -1, depth);
            }

            lua_pop(L, 1);
        }

        if (m_config.showMetatables && lua_getmetatable(L, absTable)) {
            if (ImGui::TreeNodeEx("__metatable", ImGuiTreeNodeFlags_SpanAvailWidth)) {
                DrawTableContents(L, -1, depth + 1, false);
                ImGui::TreePop();
            }
            lua_pop(L, 1);
        }
    }

    void DrawValueNode(lua_State* L, const std::string& key, int valIdx, int depth) {
        int absVal = lua_absindex(L, valIdx);
        int t = lua_type(L, absVal);

        switch (t) {
            case LUA_TTABLE: {
                const void* ptr = lua_topointer(L, absVal);
                // Prevent immediate self-reference cycles like _G._G
                if (key == "_G" && depth == 0) {
                    ImGui::Text("%s: table (%p) [self]", key.c_str(), ptr);
                    break;
                }
                if (ImGui::TreeNodeEx(key.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth, "%s: table (%p)", key.c_str(), ptr)) {
                    DrawTableContents(L, absVal, depth + 1, false);
                    ImGui::TreePop();
                }
                break;
            }
            case LUA_TSTRING:
                ImGui::Text("%s: \"%s\"", key.c_str(), lua_tostring(L, absVal));
                break;
            case LUA_TNUMBER:
                if (lua_isinteger(L, absVal))
                    ImGui::Text("%s: %lld", key.c_str(), static_cast<long long>(lua_tointeger(L, absVal)));
                else
                    ImGui::Text("%s: %.6g", key.c_str(), lua_tonumber(L, absVal));
                break;
            case LUA_TBOOLEAN:
                ImGui::Text("%s: %s", key.c_str(), lua_toboolean(L, absVal) ? "true" : "false");
                break;
            case LUA_TFUNCTION:
                ImGui::TextDisabled("%s: function (%p)", key.c_str(), lua_topointer(L, absVal));
                break;
            case LUA_TUSERDATA:
            case LUA_TLIGHTUSERDATA:
                ImGui::TextDisabled("%s: userdata (%p)", key.c_str(), lua_topointer(L, absVal));
                break;
            default:
                ImGui::TextDisabled("%s: %s", key.c_str(), lua_typename(L, t));
                break;
        }
    }
};

} // namespace ImGuiLua
