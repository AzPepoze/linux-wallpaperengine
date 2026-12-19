-- Writes text to a generated file only when the file is missing or its content differs,
-- so unchanged outputs keep their mtime and do not trigger recompiles.
function main(filepath, text)
    if os.isfile(filepath) and io.readfile(filepath, {encoding = "binary"}) == text then
        return false
    end
    io.writefile(filepath, text, {encoding = "binary"})
    return true
end
