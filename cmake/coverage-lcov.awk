/^SF:/ {
    source = substr($0, 4)
    delete excluded
    in_excl = 0
    lineno = 0
    while ((getline src_line < source) > 0) {
        lineno++
        if (index(src_line, "LCOV_EXCL_START") > 0) in_excl = 1
        if (in_excl) excluded[lineno] = 1
        if (index(src_line, "LCOV_EXCL_STOP") > 0) in_excl = 0
    }
    close(source)
    print
    next
}
/^DA:|^BRDA:/ {
    split(substr($0, index($0, ":") + 1), fields, ",")
    if (!(fields[1] in excluded)) print
    next
}
{ print }
