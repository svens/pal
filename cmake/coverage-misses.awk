function fail(message)
{
	print "coverage-misses.awk: " message > "/dev/stderr"
	failed = 1
	exit 1
}

function flush_line(    key, side)
{
	for (key in counted)
	{
		if (!(key in taken))
		{
			missed[substr(key, 1, 1)] = 1
		}
	}
	for (side = 1; side <= 2; side++)
	{
		if (side in missed)
		{
			print path ":" line ": branch never " (side == 1 ? "true" : "false")
		}
	}
	split("", counted)
	split("", taken)
	split("", missed)
}

function flush_range()
{
	if (!range_start)
	{
		return
	}
	if (range_start == range_end)
	{
		print path ":" range_start ": line not covered"
	}
	else
	{
		print path ":" range_start "-" range_end ": lines not covered"
	}
	range_start = 0
}

FILENAME != "-" {
	uncovered[$0] = 1
	next
}

/^\/.*:$/ {
	flush_line()
	flush_range()
	file = substr($0, 1, length($0) - 1)
	if (index(file, root "/") != 1)
	{
		fail(file " is not below " root)
	}
	path = substr(file, length(root) + 2)
	in_excluded = 0
	files++
	next
}

/^ *\|  Branch \([0-9]+:[0-9]+\): \[.*\]$/ {
	if (reported)
	{
		next
	}
	split($0, part, /[][()]/)
	split(part[4], sides, /, */)
	for (side = 1; side <= 2; side++)
	{
		if (sides[side] !~ /Folded/)
		{
			counted[side, part[2]] = 1
			if (sides[side] !~ /: *0$/)
			{
				taken[side, part[2]] = 1
			}
		}
	}
	next
}

/^ *[0-9]+\| *[0-9.]*[kMGTPEZY]?\|/ {
	if (path == "")
	{
		fail("source line before file name")
	}
	flush_line()
	line = $0 + 0
	if (index($0, "LCOV_EXCL_START"))
	{
		in_excluded = 1
	}
	is_uncovered = !in_excluded && ((file ":" line) in uncovered)
	reported = in_excluded || is_uncovered
	if (!is_uncovered)
	{
		flush_range()
	}
	else
	{
		range_start = range_start ? range_start : line
		range_end = line
	}
	if (index($0, "LCOV_EXCL_STOP"))
	{
		in_excluded = 0
	}
}

END {
	if (failed)
	{
		exit 1
	}
	if (!files)
	{
		fail("no coverage data")
	}
	flush_line()
	flush_range()
}
