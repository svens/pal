def code: .[7] == 0;
def skipped: .[7] == 2;
def gap: .[7] == 3;

def body: [.regions[] | select(.[5] == 0 and code)] | min_by(.[0:2]);

def body_key: "\(.filenames[0]):\(body[0:4])";

def is_placeholder: .count == 0 and (.regions | length) == 1;

def line_counts:
	[.regions[] | select(.[5] == 0)] as $regions
	| [$regions[] | select(code)] as $code
	| [$regions[] | select(skipped)] as $skipped
	| [$regions[] | select(gap) | .[2:4]] as $gap_ends
	| body as $body
	| range($body[0]; $body[2] + 1) as $line
	| [$code[] | select(.[0] == $line)] as $starting
	| [$code[] | select(.[0] < $line and $line <= .[2])] as $enclosing
	| any($skipped[]; (.[0] < $line or (.[0] == $line and .[1] == 1)) and $line <= .[2]) as $is_skipped
	| any($starting[]; .[0:2] | IN($gap_ends[])) as $follows_gap
	| [
		$starting[][4],
		if $is_skipped or $follows_gap or $enclosing == [] then empty else ($enclosing | max_by(.[0:2]))[4] end
	] as $counts
	| select($counts != [])
	| {
		line: $line,
		owner: [$body[0] < $body[2], $body[0]],
		count: ($counts | max)
	};

.data[0]
| INDEX(.files[]; .filename) as $files
| [.functions[] | select($files[.filenames[0]])]
| INDEX(.[] | select(is_placeholder | not); body_key) as $detailed
| [
	.[]
	| select((is_placeholder | not) or ($detailed[body_key] | not))
	| .filenames[0] as $file
	| line_counts + {file: $file}
]
| group_by([.file, .line])[]
| (map(.owner) | max) as $owner
| select(all(.[] | select(.owner == $owner); .count == 0))
| "\(.[0].file):\(.[0].line)"
