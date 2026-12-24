-- Reads a file byte for byte. Rule scripts have no io global, so they import this module instead.
function main(filepath)
    return io.readfile(filepath, {encoding = "binary"})
end
