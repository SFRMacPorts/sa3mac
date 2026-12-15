-- Deterministic, human-editable Lua save file serializer & validator.
-- Produces clean `return { ... }` Lua data tables that players and modders can
-- inspect or edit directly; deserializes strictly via the sandboxed pure-data
-- loader provided by the C I/O bridge (no globals, no bytecode, step-capped).

local M = {}

local MAX_DEPTH = 32

local RESERVED = {
    ["and"] = true, ["break"] = true, ["do"] = true, ["else"] = true,
    ["elseif"] = true, ["end"] = true, ["false"] = true, ["for"] = true,
    ["function"] = true, ["goto"] = true, ["if"] = true, ["in"] = true,
    ["local"] = true, ["nil"] = true, ["not"] = true, ["or"] = true,
    ["repeat"] = true, ["return"] = true, ["then"] = true, ["true"] = true,
    ["until"] = true, ["while"] = true,
}

local function is_ident(s)
    return type(s) == "string"
        and not RESERVED[s]
        and s:match("^[A-Za-z_][A-Za-z0-9_]*$") ~= nil
end

local function is_finite_number(v)
    return type(v) == "number" and v == v and v ~= math.huge and v ~= -math.huge
end

local function format_number(v)
    if not is_finite_number(v) then
        error("save data cannot contain NaN or infinity", 0)
    end
    if math.type and math.type(v) == "integer" then
        return tostring(v)
    end
    if v == math.floor(v) and math.abs(v) < 9007199254740992 then
        return string.format("%.0f", v)
    end
    return string.format("%.17g", v)
end

local function format_key(k)
    local tk = type(k)
    if tk == "string" then
        if is_ident(k) then
            return k
        end
        return "[" .. string.format("%q", k) .. "]"
    elseif tk == "number" then
        return "[" .. format_number(k) .. "]"
    else
        error("unsupported save table key type: " .. tk, 0)
    end
end

local function compare_keys(a, b)
    local ta, tb = type(a), type(b)
    if ta == tb then
        return a < b
    end
    -- Numbers before strings for deterministic ordering
    if ta == "number" then
        return true
    end
    if tb == "number" then
        return false
    end
    return tostring(a) < tostring(b)
end

-- Returns true iff t is a pure 1..n sequence with no other keys.
local function is_pure_sequence(t)
    local count = 0
    local max_i = 0
    for k in pairs(t) do
        if type(k) ~= "number" or k < 1 or k ~= math.floor(k) then
            return false, 0
        end
        count = count + 1
        if k > max_i then
            max_i = k
        end
    end
    return count > 0 and count == max_i, max_i
end

local function is_short_scalar_list(t, n)
    if n > 12 then
        return false
    end
    local approx_len = 0
    for i = 1, n do
        local v = t[i]
        local tv = type(v)
        if tv == "table" then
            return false
        end
        if tv == "string" then
            approx_len = approx_len + #v + 4
        else
            approx_len = approx_len + 8
        end
        if approx_len > 72 then
            return false
        end
    end
    return true
end

local function serialize_value(v, indent, depth, seen)
    local tv = type(v)
    if tv == "nil" then
        return "nil"
    elseif tv == "boolean" then
        return v and "true" or "false"
    elseif tv == "number" then
        return format_number(v)
    elseif tv == "string" then
        return string.format("%q", v)
    elseif tv == "table" then
        if depth > MAX_DEPTH then
            error("save table nested too deeply (max " .. tostring(MAX_DEPTH) .. ")", 0)
        end
        if seen[v] then
            error("save table contains a reference cycle", 0)
        end
        seen[v] = true

        local is_seq, seq_n = is_pure_sequence(v)
        if is_seq then
            if is_short_scalar_list(v, seq_n) then
                local parts = {}
                for i = 1, seq_n do
                    parts[i] = serialize_value(v[i], indent, depth + 1, seen)
                end
                seen[v] = nil
                return "{ " .. table.concat(parts, ", ") .. " }"
            end
            local next_indent = indent .. "  "
            local lines = { "{" }
            for i = 1, seq_n do
                lines[#lines + 1] = next_indent
                    .. serialize_value(v[i], next_indent, depth + 1, seen)
                    .. ","
            end
            lines[#lines + 1] = indent .. "}"
            seen[v] = nil
            return table.concat(lines, "\n")
        end

        local keys = {}
        for k in pairs(v) do
            local tk = type(k)
            if tk ~= "string" and tk ~= "number" then
                seen[v] = nil
                error("unsupported save table key type: " .. tk, 0)
            end
            keys[#keys + 1] = k
        end
        if #keys == 0 then
            seen[v] = nil
            return "{}"
        end
        table.sort(keys, compare_keys)

        local next_indent = indent .. "  "
        local lines = { "{" }
        for i = 1, #keys do
            local k = keys[i]
            local val = v[k]
            if val ~= nil then
                lines[#lines + 1] = next_indent
                    .. format_key(k) .. " = "
                    .. serialize_value(val, next_indent, depth + 1, seen)
                    .. ","
            end
        end
        lines[#lines + 1] = indent .. "}"
        seen[v] = nil
        return table.concat(lines, "\n")
    else
        error("unsupported save value type: " .. tv, 0)
    end
end

--- Deep-copies and validates that `val` is plain serializable Lua data
--- (nil, boolean, finite number, string, or acyclic plain table).
function M.sanitize_copy(val, depth, seen)
    depth = depth or 0
    seen = seen or {}
    local tv = type(val)
    if tv == "nil" or tv == "boolean" or tv == "string" then
        return val
    elseif tv == "number" then
        if not is_finite_number(val) then
            error("save data cannot contain NaN or infinity", 0)
        end
        return val
    elseif tv == "table" then
        if depth > MAX_DEPTH then
            error("save table nested too deeply (max " .. tostring(MAX_DEPTH) .. ")", 0)
        end
        if seen[val] then
            error("save table contains a reference cycle", 0)
        end
        seen[val] = true
        local out = {}
        for k, v in pairs(val) do
            local tk = type(k)
            if tk ~= "string" and tk ~= "number" then
                seen[val] = nil
                error("unsupported save table key type: " .. tk, 0)
            end
            if tk == "number" and not is_finite_number(k) then
                seen[val] = nil
                error("save table key cannot be NaN or infinity", 0)
            end
            out[k] = M.sanitize_copy(v, depth + 1, seen)
        end
        seen[val] = nil
        return out
    else
        error("unsupported save value type: " .. tv, 0)
    end
end

--- Serializes a save data table into deterministic Lua source (`return { ... }`).
function M.serialize(data)
    if type(data) ~= "table" then
        error("save serializer expects a table", 0)
    end
    local body = serialize_value(data, "", 0, {})
    return "-- Sonic Advance 3 Lua Save File (hand-editable; changes are respected on load)\nreturn " .. body .. "\n"
end

--- Deserializes a `.lua` save file string using the sandboxed C pure-data loader.
function M.deserialize(io_bridge, text, chunk_name)
    if type(text) ~= "string" then
        return nil, "save text must be a string"
    end
    return io_bridge.load_lua_data(text, chunk_name or "save.lua")
end

return M
