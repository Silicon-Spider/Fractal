// Fractal - include/fractal/search.hpp
//
// The search (docs/SPEC.md 5.3, 5.4, 5.5, 6, 6.1 steps 1 to 10, 6.2, 6.3; NT3-NT6, NA1-NA6,
// NA9; step 8 of spec 14.2, its first four pieces): the values a search returns, the option
// scores the turn generator orders turns by, the candidate set, the budget rule, alpha-beta over
// whole turns with the proof rules, the transposition table's probe and store
// (include/fractal/tt.hpp holds the table), the hint, PVS, the driver (iterative deepening with
// aspiration windows), quiescence (6.2): the value at the horizon, the q-node with its scorer,
// exchange test, evasions and caps, check status from the evaluation's royal flags, and the
// table at the horizon; and the heuristics' ground (THE DEPTH A CLAIM IS OF; THE HEURISTICS):
// their switches and numbers, the typing of a result found at less than the depth its user
// needs, and the static evaluation at a node of depth 1 or more. Each heuristic is one switch
// of SearchOptions, built in a commit of its own (docs/gates/G1c-heuristics.md); a switch not yet
// built reads nothing. The order's four switches (BRANCHES LAST, docs/gates/G1c-turn-order.md; NEUTRAL
// BOARDS, docs/gates/G1c-travel-and-checks.md) and the root's mate check (THE ROOT'S MATE CHECK,
// docs/gates/G1c-mate-check.md) came after them and go off with them. Time and threads live in the
// engine object. SearchOptions::plain() is the
// first piece's search, node for node, kept as the tests' reference; with every switch of the
// heuristics, the order's four and the mate check off (set_heuristics(false)) and the turn finder off (it is no
// heuristic and keeps its own setting) the search is the quiescence piece's, node for node; with quiescence_turns 0
// as well, the driver's.
//
// New code written for Fractal, from the spec's text. It reads the rules engine copied from
// Temporal-5D only through its public headers and implements no rule: which turns are legal
// is the turn generator's answer (t5d/turngen.hpp), check status is t5d::in_check's, and the
// depth-first detector is t5d::detect_mate. It never calls per-move exact legality nor the
// unbudgeted verdict functions (CLAUDE.md; spec 6.3, NF13); tools/check_search_calls.py holds
// these files to that. No hand-crafted evaluation: the only evaluator is the net, through
// fractal::Evaluator. No floating point in any decision: the generator's interface takes
// doubles, and every double given to it or read from it is an integer, converted exactly.
//
// THE DEFINITIONS, in this file's words, with the spec's sections.
//
// VALUES (6.1 step 9, 6.3). A Value is an int. The evaluation lies in -kScoreClamp ..
// kScoreClamp (net.hpp: 32,000). PLY counts whole turns from the root (the root is ply 0);
// no node is deeper than kMaxPly. The side to move at a node at ply p that has no legal turn
// and is in check is MATED there, and its score is -(kMate - p), kMate = kScoreClamp +
// kMaxPly + 1: every MATE SCORE has magnitude kMate - p >= kScoreClamp + 1, so it lies
// outside the evaluation's clamp, and a mate sooner scores further out. A STALEMATE (no legal
// turn, not in check) scores exactly 0, a draw. A mate score's DISTANCE is p, the ply of the
// mated node, counted from the root of the search that found it. A score with one side to
// move is never assumed to be the negative of the score of the same position with the other
// side to move (G1b-eval.md ruling 13): negamax's negation of a child's value is the only
// negation.
//
// RESULTS (6.3). A search result is a value, a BOUND and a PROVEN bit. The bound is what the
// value says of the node within the window it was searched with, alpha-beta's usual reading
// with the honest-bounds rule applied: EXACT, LOWER (the node is worth at least the value),
// UPPER (at most), or NONE (nothing). PROVEN means the claim holds of a FULL-WIDTH VALUE of the
// node to at least its depth: the minimax value of a tree that takes every legal turn at every
// node, takes its verdicts from the rules engine, and has the HORIZON'S VALUE no sooner than
// `depth` turns below the node - and not merely of the turns this search looked at. The
// horizon's value is the static evaluation with quiescence off, and Q, the quiescence value,
// with it on (THE HORIZON, below); at a q-node the claim is of Q with the node's turns left.
// Without the table (or where no entry deeper than asked was used) that is the value plain
// minimax gives over every legal turn the generator yields to the same depth, with the same
// horizon's value at depth 0; a hit from a deeper entry makes it the value of a deeper tree
// (THE TABLE, below). A mate claim holds of the game at any depth, as a bound on its distance
// where quiescence found it (THE HORIZON, "Mates and the game"). A result with bound NONE is
// never proven.
//  - A child's result (v, bound, proven), seen from its parent, is a move worth -v: an exact
//    child gives the move's worth both ways; a child's UPPER bound is a LOWER bound on the
//    move, and a child's LOWER bound an UPPER bound on it. Only a proven child gives either.
//  - A node's LOWER claim is proven when a searched turn whose worth equals the node's value
//    is proven to be worth at least that. Its UPPER claim is proven when no turn was
//    skipped and every searched turn is proven to be worth at most its value. EXACT needs
//    both.
//  - A node SKIPPED A TURN when it stopped pulling turns while legal turns may have been left
//    unsearched, for any reason: the candidate set, a stopped or failed generator, the one
//    turn the detector or the turn finder gave, the node limit. An alpha-beta cut-off is not a skip; it
//    returns a lower bound as alpha-beta does. Neither is a cut-off by the hint, nor a cut by
//    the table (THE TABLE). A node that skipped a turn never returns an
//    EXACT or an UPPER bound: exact becomes LOWER and upper becomes NONE. So it can prove a
//    win for its mover and never a loss.
//  - The bound follows the node's OWN skips; the proven bit follows everything below it. A
//    node that skipped nothing itself keeps alpha-beta's bound when a child skipped, and its
//    proven bit then says whether the claim still reaches the full-width value: below a
//    candidate-limited child it usually does not (that child's lower bound proves nothing of
//    the turn from below), so such a result is, for example, EXACT and not proven.
//  - A mate score is carried only by a proven result. A node that skipped a turn carries a
//    mate score only as a win for its mover (positive, LOWER): a losing mate score there is
//    replaced by -kScoreClamp, bound NONE, not proven. A node whose window types its value
//    EXACT, whose exact claim is not proven but whose value is a mate score, keeps the half of
//    the claim it did prove (ruling 21, applied at the node that found the mate): a mating
//    score whose best turn is proven worth at least it becomes LOWER, proven; a mated score of
//    a node that skipped nothing and each of whose turns is proven worth at most its value
//    becomes UPPER, proven. Each half rests only on the condition the bullets above give for
//    that half, so it claims nothing they do not; it only stops a proven win (or loss) being
//    dropped because a sibling of the mating turn was not proven at most (a candidate-limited
//    child's unproven lower bound, say). A value that is not a mate score keeps EXACT, not
//    proven. Any other result that is not proven and whose value is a mate score is replaced
//    by the clamp of its sign, +-kScoreClamp, bound NONE. Hence an unproven score is never a
//    mate, and a reported mate holds of the full-width value, so of the game: a proven LOWER or
//    EXACT mate score for the mover is a win (proves_win), a proven UPPER or EXACT mated score
//    a loss (proves_loss). node_result() gives a node's result by these rules.
//
// ORDERING VALUES (5.3, NT4). One integer per piece kind, read from the loaded net: the mean
// of that kind's material weights in the net's material table over its OWN-side kind rows -
// the 64 view squares - and the five output stacks, 320 weights, rounded toward minus
// infinity (the rounding of 8.4's rescales). The unmoved rows are not read. They are search
// constants, never an evaluation term. Captures are ordered by their RANKS: a kind's rank is
// the number of distinct ordering values below its own (0..11), so kinds of equal value
// share a rank and the order of the ranks is the order of the values.
//
// OPTION SCORES (5.3, NT3). The main search's scorer (ScoreRole Root and Below; quiescence has
// its own, below) gives each option of a turn start's playable boards (the generator's axes; n
// of them) an integer, in bands. A board is MANDATORY when the
// engine says the mover must still play it (GameState::mandatory), OPTIONAL when it is
// another playable board of the mover's. A move is QUIET unless it captures or promotes.
//  - Leaving any board, and the arrival half of a non-branching jump onto another playable
//    board: 0, or the neutral score where NEUTRAL BOARDS (below) gives it. A jump is
//    scored once, on the board it leaves.
//  - A quiet move on a mandatory board: 1 + its QUIET RANK, 0 .. L - 1 (KILLERS AND HISTORY,
//    below; with both off L = 1 and every quiet move scores 1). So leaving a mandatory board
//    scores below every quiet move on it.
//  - A capture or promotion, on any playable board: C + key, key = victim slot x 12 +
//    attacker slot, the victim slot 1 + the victim's rank for a capture and 0 for a promotion
//    that captures nothing, the attacker slot 11 - the moving piece's rank: by the victim's
//    value, then the attacker's, the lowest attacker first. key <= kMaxCaptureKey (155).
//  - A quiet move on an optional board: -O + its quiet rank. So leaving an optional board
//    (0) scores above every quiet move on it.
//  - With BRANCHES LAST on (below), a move that branches and does not promote, whatever it
//    captures: as a quiet move of quiet rank 0, so 1 on a mandatory board, -O on an optional one.
//  - A sub-move of the hint (6.1: the transposition table's turn, when it could not be
//    replayed whole), on the board it leaves: H plus the score above. Up to kMaxHintMoves
//    packed sub-moves (tt.hpp); an option move is hinted when it matches one.
// The constants are set PER POSITION from n and the number of quiet levels L:
//    C = n x L + 1,   O = n x (C + kMaxCaptureKey) + 1,   H = (n + 1) x O,
// and a layout is used only while (min(n, kMaxHintMoves) + 1) x H <= 2^53, so that every sum
// of n option scores is an integer a double holds exactly (with L = 1, up to 131,019 playable
// boards; with killers or history on and history_max at its default, L = 32,771 and up to
// 4,095; a position beyond that builds no generator - see THE BUDGET RULE).
//
// KILLERS AND HISTORY (5.3, NT4; SearchOptions::history, ::killers). They give a quiet move its
// QUIET RANK in the MAIN scorer (roles Root and Below, and so at a q-node in check), never in the
// quiescence scorer. With both off, L = 1 and every quiet rank is 0. With either on, L = 2 x
// history_max + 3, and a quiet move of the turn start's mover ranks: 2 x history_max + 2 when it
// equals (Move's ==) a held sub-move of the node's ply's first killer; else 2 x history_max + 1
// when it equals one of the second killer's; else history_max + h, h its history value (0 with
// history off), in -history_max .. history_max. A move on an optional board ranks the same way.
// (L is 2 x history_max + 3 whenever either is on, so that with killers off the search is history's
// alone, and with history off every quiet move that is no killer's ranks history_max.)
//  - HISTORY: one table a Search (so one a thread; nothing is shared), int16_t cells by the
//    mover's colour, the moving piece's kind AS IT STOOD (before any promotion), the destination
//    square on its destination board, and whether the move leaves its board (Move::jump()). At a
//    node of the main search of depth d >= 1 (the depth it searches at) where a quiet turn THE
//    GENERATOR YIELDED reached beta, with b = min(d x d, history_max): each sub-move of that turn
//    gets h += b - h x b / history_max, and each sub-move of every quiet turn searched at the node
//    before it (the replayed hint included when it is quiet) gets h += -b - h x b /
//    history_max, in int32_t with C++'s division, which truncates toward zero; |h| never passes
//    history_max (a test holds every h and b). A cut by the replayed hint, a table cut, a cut by
//    the detector's witness and every q-node update nothing. A turn is QUIET when none of its
//    sub-moves captures or promotes, read from its moves.
//  - KILLERS: per ply, the last two distinct quiet turns that reached beta at that ply, recorded
//    exactly where history is updated (a generated quiet turn's cut-off at a node of the main search;
//    never by the replayed hint, a table cut, the witness or a q-node), each held as its first
//    killer_moves sub-moves in the turn's order (t5d::Move by value); a new one equal to the first
//    (the same sub-moves held) changes nothing, else the first becomes the second. One array of
//    kMaxPly + 1 plies a Search, so one a thread; nothing is shared. The node's scorer reads its own
//    ply's killers; a q-node in check reads its ply's too, and records none.
//  - LIFE: run() clears the killers (they are of one search's tree); history is kept across runs
//    and iterations of one Search, as the table is. clear() empties both (and the table, when
//    there is one), and clear_heuristics() both alone (the engine's new game: every thread's).
//  - QUIESCENCE IS UNCHANGED: the quiescence scorer keeps L = 1 and every quiet rank 0, whatever
//    the switches and history_max, so that its constants, the order of its capture turns and which
//    of them Q takes depend on no history. A q-node in check orders its evasions under the main
//    scorer, so by killers and history, and its evasion cap (quiescence_evasions) searches the first
//    of them: under that cap the VALUE of an in-check q-node, and through it the value of a q-root
//    not in check whose captures give check, can depend on history and killers. The cap is a skip,
//    so such a node returns LOWER or NONE: what is CLAIMED does not depend on them, and every proven
//    claim holds of Q. With the evasion cap off, Q's value is a function of the position.
// C = n x L + 1 also weighs a capture's key against the quiet ranks of a turn's other sub-moves:
// with L = 1 the keys come first; with L large, among turns with the same number of captures and
// no quiet move on an optional board, the quiet sub-moves' ranks outweigh the capture keys. The
// best turn is still the best capture with the best quiet moves (a ruling of G1c-heuristics).
//
// BRANCHES LAST (5.3, NT3; SearchOptions::branches_last_root, ::branches_last_below; arm NX37 in the
// wider form of docs/gates/ideas-2026-12-31.md, ruling 5 (a)). Two switches of the MAIN scorer's order,
// both on by default: the first is the root's (role Root), the second every other main scorer's (role
// Below: a node below the root, and a q-node in check). A sub-move BRANCHES when it makes a new
// timeline (Move::branching(): it lands on a history board, or it is the J6 twin of a jump). Where the
// switch is on, a sub-move that branches and does not promote RANKS LAST of the quiet moves, whatever
// it captures: its quiet rank is 0 (killers and history don't rank it, and no killer hit is counted),
// and a capture leaves the capture band. So it scores 1 on a mandatory board - above leaving the board,
// below every quiet move there whose rank is above 0 - and -O on an optional board. A hinted one has H
// on top of that, so it keeps the hint's band; a promotion that branches keeps its place in the capture
// band. The rule reads the sub-move, not the turn: a turn that branches on a mandatory board and
// captures without branching on another still sums in the capture band; one that branches from an
// optional board sums below zero, whatever its other boards play.
//  - AT THE ROOT, which takes every legal turn, the rule changes the order and leaves no turn out by
//    itself. Where the root's generator stops at its budget, or the search is cut short, what stays
//    unsearched is what the order puts last: the turns that branch now, a mate in one among them
//    perhaps (NM16).
//  - BELOW THE ROOT turns are left out by it as well, each a skip: a branching capture from an optional
//    board is no candidate (THE CANDIDATE SET); one from a mandatory board lies behind a late-move
//    cap's stop (LATE-MOVE CAPS); and a quiet turn of two or more sub-moves that holds a branching one
//    is skipped by board rank more often, since that sub-move ranks below nearly every other option of
//    its board (BOARD-RANK PRUNING).
//  - AT A Q-NODE IN CHECK the evasion cap searches the first turns of this order, so a capture that
//    branches may be among the evasions it leaves: a skip, as any it leaves.
//  - A turn that captures is not QUIET (LATE TURNS), whatever its moves rank: it isn't counted towards
//    a cap, reduced, or skipped by board rank. A branching option's low score does count when the other
//    options of its board are ranked (BOARD-RANK PRUNING).
//  - The quiescence scorer never reads the switches: which capture turns Q takes, and in what order,
//    does not depend on them.
//  - THE TURN FINDER tries its moves in this order too, by the switch of the node that asks it (THE TURN
//    FINDER), so a single move that makes a timeline is tried after every one that makes none and scores
//    above it. The turn it gives may differ; whether there is one does not.
//
// WHAT A SUM TELLS (5.3, NT3; proof). Write a turn's sum S as h x H - k x O + P: h the hinted
// sub-moves it holds (0 <= h <= min(n, kMaxHintMoves): a turn plays each board once), k its
// quiet moves on optional boards (0 <= k <= n), and P the sum over its n boards of the rest of
// each option's score - 0 for leaving or an arrival, 1 + rank (at most L) for a quiet move on
// a mandatory board, the rank (at most L - 1) for one on an optional board, C + key (at most
// C + kMaxCaptureKey) for a capture or promotion. So 0 <= P <= n x (C + kMaxCaptureKey) = O -
// 1, and, with R = -k x O + P, -n x O <= R <= O - 1, that is 0 <= R + n x O <= H - 1. Hence,
// exactly, from S alone and for any n:
//    h = floor((S + n x O) / H);   k = -floor((S - h x H) / O);   P = S - h x H + k x O;
// and the turn holds a capture or promotion exactly when P >= C, because without one P <= n x
// L < C and with one P >= C. The same bounds give the order: more hinted sub-moves sum
// higher, whatever else (H exceeds R's whole range); then fewer quiet moves on optional
// boards (O exceeds P's range); then, among turns with no quiet move on an optional board,
// a capture or promotion sums higher than none. A turn with no hinted sub-move sums below
// zero exactly when it plays a quiet move on an optional board; one with a hinted sub-move
// sums at least H - n x O = O > 0.
// With BRANCHES LAST on, read "a quiet move" in this proof as "a quiet move, or a branching one that
// does not promote", and "a capture or promotion" as "an option of the capture band": such a move
// scores as a quiet move of rank 0, so every bound above stands. The reading then tells which bands'
// options a turn holds, not whether it captures: a turn all of whose captures branch without promoting
// reads as one with none.
//
// NEUTRAL BOARDS (5.3, NT3; SearchOptions::neutral_landing, ::neutral_optional; docs/gates/G1c-travel-and-checks.md).
// Two switches of the MAIN scorer's order (roles Root and Below, so a q-node in check too), both on by default. Each
// gives the NEUTRAL SCORE N, in place of 0, to one kind of board that a turn moves no piece FROM. N is the score of a
// quiet move on a mandatory board that is no killer's and has no history: 1 + history_max, or 1 with killers and
// history both off.
//  - neutral_landing: the arrival half of a jump onto a mandatory board, which the jump plays as well;
//  - neutral_optional: leaving an optional board, and the arrival half of a jump onto one.
// Leaving a mandatory board, which only a turn that brings the present back may do, stays at 0: no higher than that
// board's lowest quiet move (5.3). (A third switch, for it, was tried and left out. Beside these two it gained no
// strength, though it finds some of NM16's mates in one that they don't: the report.)
// Why: with both off a turn's sum grows with the number of boards it moves a piece from. One jump that plays two
// mandatory boards sums a quiet move's score below two quiet moves; and a capture on an optional board, beside any quiet
// move on a mandatory one, sums above every capture on the mandatory board that leaves the optional one alone.
//  - WHAT A SUM TELLS holds as it stands: 1 <= N <= L, so a turn with no capture still has 0 <= P <= n x L < C. So the
//    candidate set does not depend on them.
//  - With BRANCHES LAST on, a move put last still scores 1 on a mandatory board and -O on an optional one, so never
//    above N. A jump's J6 twin branches and plays no second board, so it has no arrival half to score.
//  - Board-rank pruning's record keeps 0 for these boards (BOARD-RANK PRUNING), so no sub-move's rank changes.
//  - The quiescence scorer never reads them, so Q does not depend on them.
//  - THE TURN FINDER tries the turns of one move by their sums, these scores among them.
//
// THE QUIESCENCE SCORER (5.3's bands, 6.2; ScoreRole::Quiescence). The capture search at the
// horizon orders a turn start's turns under a scorer of its own, with the constants C, O and H
// of OPTION SCORES, set per position as there, and no hint band. Per option of a playable board:
//  - a capture that QUALIFIES (THE EXCHANGE TEST, below): C + key, the capture band, as above;
//  - a promotion, capturing or not, to the BEST KIND the rules allow - the highest ordering
//    value among the promotions of that move, the first in t5d::generate_moves' order among
//    equals: C + key, whatever the exchange test says. The engine lists one move per kind, all
//    with one key; the other kinds go to the optional band, so that one pawn does not fill the
//    cap of capture turns. (The J6 twin of a promoting jump reads as the jump.)
//  - on a mandatory board, its DESIGNATED QUIET MOVE: 0. It is defined from the position alone:
//    the first move of that board in generate_moves' order that neither captures nor promotes,
//    compared whole (Move's ==), so that the J6 twin of a designated jump, which differs by its
//    branching flag alone, is not designated. It is never read from the quiet rank: a designated
//    move that followed killers or history would make the horizon's value depend on the order
//    nodes were visited in. (6.2 says "best-ordered"; the two agree while every rank is 0.)
//  - leaving an optional board, and the arrival half of a jump: 0;
//  - every other option, the OPTIONAL BAND: -O + its quiet rank (leaving a board ranks 0). That
//    is a quiet move other than the designated one on a mandatory board, any quiet move on an
//    optional board, a capture that does not qualify, a promotion to another kind, and leaving
//    a mandatory board.
// The scorer is made from the node's move list in generate_moves' order (t5d::count_moves leaves
// it in the search's scratch), and copies out what it reads - each designated move, each best
// kind - so that a child's reuse of that list cannot reach it (the generator calls its scorer
// during its construction only); and from the DEFENDED SQUARES of THE EXCHANGE TEST, built from
// the node's own facts before any child is evaluated.
//
// A CAPTURE TURN is a turn with a capture-band option and no optional-band option: it holds a
// qualifying capture or a best-kind promotion, and every other board plays its designated quiet
// move, another capture-band option, is left (an optional board) or receives a jump.
//
// WHAT A SUM TELLS holds under the quiescence scorer, with k read as the optional-band options
// (proof). Write S = h x H - k x O + P: h = 0 (no hint); k the boards whose option is in the
// optional band (0 <= k <= n); and P the sum over the n boards of the rest of each option's
// score - C + key (at most C + kMaxCaptureKey) for a capture-band option, 0 for a designated
// move, an optional board left or an arrival, the quiet rank (at most L - 1) of an
// optional-band option. So 0 <= P <= n x (C + kMaxCaptureKey) = O - 1, as before; R = S lies in
// -n x O .. O - 1; and BandLayout::read gives h = 0, k and P exactly. A turn with no capture-band
// option has P <= n x (L - 1) < C; one with such an option has P >= C. Hence a turn is a capture
// turn exactly when its reading has k = 0 and P >= C, and that is exactly when S >= C: a capture
// turn sums at least C; any other turn sums below C (k >= 1: S <= -O + O - 1 < 0; k = 0 with no
// capture-band option: S = P < C). The generator emits turns in non-increasing sum, so its
// capture turns come first, and once its bound() is below C none is left. Three worked shapes
// (L = 1; two boards: C = 3, O = 317; three boards: C = 4, O = 478; k the capture's key):
//  (i) A and B mandatory; a qualifying capture on A and B's designated move: 3 + k + 0, a capture
//      turn; the capture with another quiet move on B: 3 + k - 317 < 0, not one.
//  (ii) A and B mandatory; a capturing jump from A onto B that does not branch: A's departure
//      3 + k, B's arrival 0, a capture turn; its J6 twin after B's designated move: 3 + k + 0,
//      a second capture turn, with another successor.
//  (iii) A and B mandatory, C optional; a capture on A that branches and rewinds the present, so
//      that B may be left: A 4 + k, B left -478, C left 0, below 0 and NOT a capture turn; with
//      B's designated move instead, 4 + k, a capture turn if that move is legal.
// WHAT IT COSTS: the designated move is only pseudo-legal. Where it cannot be played (a pinned
// piece, a royal stepping into an attack), no turn holds it, and the position has no capture
// turn whatever captures it has; and a capture that rewinds the present keeps only its "play the
// designated moves" form. The set of capture turns is still a function of the position alone.
//
// THE EXCHANGE TEST (6.2; SearchOptions::exchange_test, on by default, arm NX1's switch; off:
// every capture qualifies). A capture qualifies when its victim's ordering value is at least its
// attacker's (the moving piece as it stood, before any promotion), or no enemy relation defends
// its victim: no fact of the turn start that is a defence, whose attacker is of the victim's
// colour, with the victim's timeline, half-turn and square - a capturing move's to_timeline,
// to_half_turn and to_square, or for en passant the captured pawn's square (aux_square), as
// RelationFact has it (capture_victim). Only defences onto a head board are read (a passed copy
// counting as its head: relations.hpp's is_input), so a victim on a HISTORY board, the victim of
// a capture that branches, is never defended and such a capture always qualifies; the J6 twin
// of a capturing jump carries the jump's coordinates and is looked up at the head's. Under the
// scopes ATTACKS ALONE and NONE no defence was read, and every victim is taken as defended
// (defended_squares). The ordering values decide which captures qualify and order them; they
// are never added to a score.
//
// THE CANDIDATE SET (5.5, NT6). At the root, every legal turn. Below it, MANDATORY BOARDS
// ONLY: a turn is a candidate when it plays no quiet move on an optional board (with BRANCHES
// LAST on below the root, nor a branching move there that does not promote). The node
// stops pulling when the generator's bound() is below zero - by the proof above, every turn
// left then plays such a move on an optional board and holds no hinted sub-move - and it
// passes over a turn it pulls that is not a candidate (one whose sum shows k > 0; with no
// hinted sub-move, every turn after it is no candidate either, and it stops). WIDENING and
// the MATE GUARD (6.3): while the node has searched no turn, or its best value is a mated
// score, the limit does not apply - it pulls from the full set - so a node with no legal turn
// in the candidate set is not taken as mated, and a node all of whose candidates are mated
// goes on to the turns that may escape. The limit is a switch (SearchOptions::
// candidate_limit; off: the full set everywhere), as NM15 needs.
//
// THE BUDGET RULE (5.4, NT5). Every generator spends one budget over its life, in generator
// nodes and positions held: SearchOptions::generator_nodes (at least 1) plus the position's
// pseudo-legal move count (t5d::count_moves), so always more than the move count, and at most
// SearchOptions::generator_stored positions held at once (SearchBudget::max_stored); never the
// wall clock. Behind both stays the engine's memory ceiling (2 GiB, SearchBudget::max_bytes), a
// ceiling in BYTES BY ESTIMATE, which may differ between targets and so must decide nothing in
// a deterministic search: the budgets are meant to bind first, and the search COUNTS what
// stopped each generator and each detector call, and the turn finder's generator when it was the
// ceiling, so that a run shows whether the ceiling ever bound. The engine's statistics name no limit; the search reads the stop (BudgetStop) from
// what they record: the memory flag (SearchStats::stopped_by_memory); else more positions held
// than the budget allowed (SearchStats::stored > max_stored, which only that limit's stop
// leaves); else the node budget, the one limit left (no time limit is ever set). A stop by
// positions held is a stop like any other: it proves nothing, and the node goes on as below. A generator stopped
// by its budget proves nothing: the turns it yielded are searched and the node returns at
// most a lower bound. A generator that throws is destroyed at once, proves nothing and is
// never asked again; it is treated as a stopped one. A node whose generator yielded no turn
// and was stopped, threw, or could not be built (the scorer's layout does not fit) asks the
// depth-first detector (t5d::detect_mate, Detector::Hypercuboid) under a second budget,
// SearchOptions::detector_nodes and detector_stored. If the detector finds a legal turn, its
// witness is replayed whole - each move checked as pseudo-legal and applied, then the turn
// submitted under the engine's check ruling, the submission test - and searched as the node's
// one turn; a witness that fails the replay proves nothing. If the detector proves there is no
// legal turn (a terminated search, never a budget stop), that stands for the generator's
// exhaustion: check status is then asked of t5d::in_check, as at an exhausted node (6.3, "the
// generator's exhaustion, then in_check"), mated if in check and stalemate otherwise; the
// detector's own split between checkmate and stalemate is not read, so that every verdict takes
// its check status from one function. If the detector stops, the node takes its static
// evaluation with bound NONE and proven clear. At the root alone a detector its node or
// positions budget stopped is asked again, both budgets doubled each time (at most
// SearchOptions::root_detector_retries times: 40 unless set lower),
// until it answers or its memory ceiling stops it, so that the root always has a legal turn when
// one exists: the best searched turn, or the first turn its generator yielded (when the node
// limit cut every turn short), or the detector's witness. Forty doublings pass any budget a
// run can spend, so at the default the root asks until it is answered. Set lower, the retries
// can run out: the root has then found no turn and proved none absent, takes the unproven
// evaluation as any node whose detector stopped does, and the outcome carries no turn and is
// not marked stopped.
// A Q-NODE's generator has the same budget, or SearchOptions::quiescence_generator_nodes in place
// of generator_nodes when that is not 0 (0 by default).
//
// THE TURN FINDER (turn_finder.hpp; SearchOptions::turn_finder, AFTER the detector by default, by the
// owner's ruling of 1 January 2027: docs/gates/G1c-selfplay-review.md, ruling 1). Spec 5.4 has a node whose generator yielded no
// turn ask the detector for one legal turn. Switched on, such a node also asks the turn finder,
// which tries every single move as a whole turn, then a search that learns a clause from every turn
// that fails (turn_clauses.hpp), then a generator that moves on as few optional boards as it can,
// then new timelines one after another, with the clauses asked for the rest of the turn:
// BEFORE the detector, or AFTER the detector's first call has stopped (at the
// root, before the detector is asked again). The rest of the rule stands. A turn it finds is
// replayed whole and searched as the node's one turn, exactly as a witness is; its generator
// exhausted with no turn is an exhausted generator's proof; and when it answers nothing, that
// proves nothing and the detector goes on as if the finder had not been asked.
//
// THE SEARCH (6.1, 6.3; NA6, NA9). Depth-first alpha-beta in negamax form, fail-soft, over
// whole turns, to a fixed depth in turns, on one thread. At depth 0, the horizon's value: the
// static evaluation through the one Evaluator the search owns, or with quiescence on the
// q-root (THE HORIZON). Above it, in order: the scorer, the generator,
// turns pulled best first within the candidate set, each child searched with the window
// (-beta, -max(alpha, best)) - or, with PVS, a null window first (THE WINDOWS, below); a
// cut-off when a value reaches beta. VERDICTS from the rules
// engine alone: a generator EXHAUSTED having yielded no turn, then t5d::in_check - mated, or
// stalemate; or, where the generator yielded no turn and stopped, threw or was not built, the
// detector's terminated proof that there is none - or, with the turn finder on, the proof of its
// generator, exhausted likewise - then t5d::in_check in the same way. In the main
// search in_check is asked at those nodes and nowhere else; a q-node with turns
// left asks it for its check status unless the royal flag spares the call (THE HORIZON, "Check
// status"), and a q-node in check, which knows its status already, never asks it twice. A NODE LIMIT, when set,
// stops the search deterministically: a node (other than the root) is not entered once the
// count of nodes entered has reached it; every node then unwinding has skipped a turn, and
// the result of a child cut short is never used.
//
// THE STOP PREDICATE (SearchSeams::should_stop) is the time piece's and the protocol's way to
// stop a search. It is polled exactly where the node limit is tested, after it and only when
// the limit has not stopped the search: at the entry of every node below the root, before the
// node is counted, and before each later root search (a new iteration or an aspiration
// re-search); the first root is always entered. Polled false, the node is entered and counted;
// so, with no node limit, the calls that returned false are the nodes entered less one (the
// first root, never polled). Polled true, the search stops exactly as the node limit stops it,
// by the same code: the node is refused, every node unwinding has skipped a turn, and
// SearchOutcome::stopped is set. A search the predicate stopped is as honest as one the node
// limit stopped: every rule of this comment about the node limit holds of it. The predicate
// is called on the search's thread, often (once a node), so it must be cheap; it takes no
// argument. A search it stopped is reproduced, counter for counter, only by a predicate that
// answers the same at the same calls: one that reads a clock is not deterministic. One more
// place polls it, and it alone (never the node limit, which does not stop a root from finding
// its turn): before each time the root asks its detector again (THE BUDGET RULE), so that in
// timed play the hard limit bounds the retries. Polled true there, the root asks no more and
// the search ends as one cut short, with no turn found; those calls are polls beyond the
// count above.
//
// THE NODE (6.1), at depth 1 or more, in order: the probe, the hint, the generator, the store.
// A node is a PV NODE when its window is wider than one (beta - alpha > 1).
//
// THE TABLE (6, NA2; 6.1 steps 1 and 10; ruling 3). Every node of depth >= 1 probes, the root
// included; depth 0 neither probes nor stores with quiescence off, and with it on only the
// q-root does (THE HORIZON, "The table at the horizon"). Mate scores are stored relative to the node and
// re-based by ply at a probe (tt.hpp); an entry whose mate, re-based, would lie past kMaxPly
// gives no bound, and its hint is still used. At a node that is neither a PV node nor the
// root, an entry at least as deep as the node whose value is usable CUTS: EXACT gives (v,
// EXACT); LOWER with v >= beta gives (v, LOWER); UPPER with v <= alpha gives (v, UPPER); each
// with the stored proven bit, unchanged. A TABLE CUT IS NOT A SKIP: the node searched no turn
// itself, and its claim is the one the storing node established; an UPPER or EXACT entry came
// from a node that skipped nothing. "No mate is reported unless every legal turn was searched"
// reads, with a table: searched by this node, or by the node whose entry it used. A DEEPER CUT
// is a table cut from an entry deeper than the node (a verdict's entry, stored at kMaxPly
// because a mated verdict holds at every depth and a stalemate at every depth of 1 or more, is
// not one at a node of depth 1 or more); the claim is then of the entry's depth,
// and the search counts them. It is not shown that a position cannot be met at two plies of
// one search (a turn may play several boards, and a branch or a reactivation moves the present
// back), so a deeper cut can occur within one run; where none occurred, every claim is of
// exactly the depth asked. Every node of depth >= 1 that was not cut short by the node limit
// STORES, except one the table cut: its result as the proof rules left it, re-based, with its
// depth; a verdict as EXACT and proven at depth kMaxPly with no turn; the unproven evaluation
// (the detector stopped too) with bound NONE, proven clear, no turn; a result with bound NONE
// for its hint alone. With the result goes the best turn, in an order it can be played: all of
// its sub-moves, marked WHOLE, when it has at most three and each packs; else the first three
// that pack, not whole. The table trusts the 64-bit key for a cut; where exactness is free (the
// hint), the key is not trusted alone. THE TAG (tt.hpp, "Who may share a table"): a shared table
// serves only searches that agree on every option that shapes a value, quiescence's four among
// them - quiescence_turns, quiescence_captures and exchange_test define the horizon's value, and
// quiescence_evasions decides where a q-node skips, as the candidate limit does at a node.
//
// THE HINT (6.1 step 5; 5.3's first row). At the root, the driver's record of the best turn of
// the last complete iteration, else the table's; below it, the table's. A hint that is WHOLE
// is REPLAYED: each packed sub-move unpacked against the state as it stands after the ones
// before it, applied, then the turn submitted under the engine's check ruling (the submission
// test). A replayed hint is the node's first turn, searched with the full window whether or not
// it is a candidate (one that is not is counted on its own); if it cuts off, no generator is
// built (a HINT CUT, LOWER, not a skip). At the root it is recorded as the fallback turn before
// its child is searched. Each turn the generator then yields is first compared with the hint's
// child - the same key AND the same position (t5d::same_position) - and the one that matches is
// passed over, before any candidate test, and never sets a skip; at a node whose generator ends
// exhausted it must have been met exactly once. One exception, on the safe side: at a
// candidate-limited node the stop on the generator's bound (THE CANDIDATE SET) is tested
// before each pull, so when every turn left is no candidate the node stops before the
// generator's copy of a replayed hint that is no candidate is pulled, and counts a skip,
// though it searched every distinct successor. (A late-move cap's stop does the same where only
// that copy is left behind it, as the copy of a hint that branches may be with BRANCHES LAST on.)
// Its result is then weaker than it might be
// (LOWER or NONE where EXACT or UPPER held), never false. A hint that could not be replayed whole (not
// whole, or the replay failed) goes to the scorer's band instead. SearchOptions::hint_replay
// off sends every hint to the band (NT3's switch).
//
// THE WINDOWS (6.1 step 7): PVS. The first turn searched at a node (the replayed hint, else the
// first turn pulled, else the witness) gets (-beta, -a), a = max(alpha, best); every later turn
// the null window (-a - 1, -a), searched again at once with (-beta, -a) when its worth w has
// a < w < beta, the second result taken. If the node limit cuts the second search short, the
// first result is taken: a lower bound on the turn, and the node, cut short, returns at most
// LOWER. SearchOptions::pvs off: every turn gets (-beta, -a), as the first piece searched.
//
// THE DRIVER (NA1). run() deepens, iteration d = 1 .. depth, on one table that persists across
// runs of one Search (clear() empties it; run() only advances its generation - and not even
// that with SearchOptions::new_generation off, for the threads of one search over one table,
// whose owner advances it once before any of them runs). Iteration d's
// root window is the whole line when d < aspiration_depth, when aspiration is off, or when the
// last complete iteration's value is a mate score or not EXACT; else (v - delta, v + delta). A
// root at or below its alpha FAILS LOW, at or above its beta FAILS HIGH: the failed side is
// widened (its delta doubled, around v; after aspiration_widenings failures of a side, that side
// is open) and the iteration searched again. Each side is clamped to +-kInfinity, where it is
// open. An iteration is COMPLETE when its root returned strictly inside its window, not cut
// short. THE OUTCOME is the last complete iteration's - unless the node limit stopped the
// search inside an iteration whose root had searched a turn to the end and held a best above
// that search's alpha: then that interrupted search's turn, line and result (LOWER or NONE by
// the proof rules), with its depth and a flag. A root that failed low never gives the outcome
// its turn. With neither, the root's replayed hint, else the first piece's fallbacks (the
// witness; the first turn pulled, with the static evaluation unproven), with depth 0: the
// result is no iteration's. Deepening ends after a complete iteration that proves a win or a
// loss, or that found no legal turn. Each iteration's report carries its principal variation
// when it is complete (the protocol's `info` lines read it), and none when it was cut short.
// Everything said here of the node limit holds of the stop predicate too.
//
// THE ROOT'S MATE CHECK (5.4, 6.3, NM16; SearchOptions::root_mate_check, on by default;
// docs/gates/G1c-mate-check.md).
// Before its first iteration run() asks whether ONE MOVE, a legal turn by itself, mates. The root's
// generator yields turns in the order of their scores and can stop at its budget before it comes to a
// mating turn; nearly every mate in one lost that way is a single move, and there are few of those.
//  - THE MOVES are t5d::generate_moves' at the root, every one of them, in its order: first those that
//    travel (Move::jump()), then those within their own board.
//  - EACH is played on a copy of the root. Unless the turn's obligations are then met (T5) and the
//    submission test passes (C4) the move alone is no legal turn, and it is dropped. The turn is
//    submitted, and unless t5d::in_check then says that the opponent is in check it is no mate. Else the
//    depth-first detector is asked of that position, with at most root_mate_nodes nodes and
//    root_mate_stored positions held. A terminated search that found no legal turn there proves the mate
//    (check status is in_check's, as at every verdict); one that stops, or throws, proves nothing, and
//    the next move is tried.
//  - THE FIRST MATE PROVEN IS THE ANSWER: the move is the outcome's turn (RootTurn::MateCheck) and its
//    whole line, and the result is (mating_at(1), LOWER, proven) - LOWER because the other turns were
//    not searched, as at a node that skipped a turn; a proven win needs one legal turn that reaches a
//    proven loss, and this is one. The outcome holds one iteration, complete, of depth 1. No node was
//    entered: every counter is 0, no node is reported to the hook, and the table is given nothing.
//  - WITH NO MATE PROVEN the search is the one it is with the check off, node for node and counter for
//    counter: the check writes nothing that a node, the evaluator, the table, history or killers read.
//  - ITS LIMIT, root_mate_total, is on the whole of it: one for every move played and what each detector
//    call spent. No call is given more than what is left, and with nothing left the check ends. It is a
//    count and never a clock, so a node-limited search stays deterministic. The node limit does not bind
//    the check, which enters no node.
//  - TOLD TO STOP. Before each move it asks SearchSeams::told_to_stop, or where that is not set the stop
//    predicate. Told to stop, it ends with no mate; the first root is entered as always, and stopped in
//    its turn, the first turn its generator yields in hand. A detector call, once made, is not
//    interrupted. (Those questions to the stop predicate are beyond the count of THE STOP PREDICATE,
//    above.)
//  - IT ALONE, AND ONLY AT THE ROOT, plays a move to find out whether it is legal, and asks the detector
//    where no generator stopped, playing the turn that the detector proves to mate. Everywhere else a
//    turn is the generator's, the detector's witness, or a hint replayed whole.
//  - ONE THREAD OF A SEARCH RUNS IT, the main one (engine.hpp): the engine switches it off for the
//    helpers. So neither the switch nor its numbers are in the table's tag: they shape no stored value,
//    and a tag that held them would refuse the helpers the main thread's table.
//  - WHAT IT DID is in SearchOutcome::mate_check, apart from the counters, whose digests and checksums
//    therefore do not hold it.
//
// THE HORIZON (6.2, NA5; 6.1 steps 2 and 3). With SearchOptions::quiescence_turns q0 > 0, a
// node of depth 0 is the Q-ROOT: a q-node with q0 turns left. Its value is Q(s, q0), defined
// from the position alone, with the net and the options that shape it (quiescence_turns,
// quiescence_captures, exchange_test, the relation scope) - never from the window, the table,
// the budgets, the node limit or the order nodes were visited in:
//  - Q(s, 0) is the static evaluation, whether or not the mover is in check (6.2: "two turns,
//    then the static eval").
//  - Mover in check, q >= 1: the maximum over EVERY legal turn of -Q(child, q - 1); with no
//    legal turn, mated at the node's ply.
//  - Not in check, q >= 1: the maximum of the static evaluation e (STAND PAT) and -Q(child,
//    q - 1) over the node's CAPTURE TURNS (A CAPTURE TURN, above): the first quiescence_captures
//    of them in the quiescence generator's order (non-increasing sum, ties broken by the
//    generator, deterministically; 0: all of them). With NO CAPTURE - no fact of the turn start
//    whose attacker is the mover's, that is not a defence and was not read on a passed board
//    (under the scope NONE, no capturing move in the move list) - Q is e and no generator is
//    built, whatever promotions there are (6.2 words it on captures alone).
// So PROVEN at a node of depth d means: the claim holds of the minimax value of a tree that
// takes every legal turn to depth d and has Q at its horizon; at a q-node with q turns left,
// of Q(s, q).
// WHY THE CAPS DIFFER (2.4 of the design). Not in check, the set searched is fixed by the
// position: it depends on no value, so it is part of Q, an alpha-beta search of it is exact, and
// reaching quiescence_captures is NOT a skip. In check, 6.3's mate guard makes the set depend
// on values (the node goes past the cap while its best is a mated score), and under a window a
// child's fail-soft bound can hide a mate from the guard; so Q in check is defined over every
// legal turn, and the cap of quiescence_evasions is a SKIP: at the cap the node pulls once
// more, and a turn that comes then is not searched and makes the node skip (it then claims at
// most a lower bound); nothing coming from an exhausted generator means every evasion was
// searched. While the best is a mated score the cap does not apply. With quiescence_evasions
// 0 nothing is capped and the search computes Q exactly. A generator stopped by its budget,
// one that threw, or a layout that does not fit is a skip, as anywhere.
// THE Q-NODE, in order: the node limit and the stop predicate, and the count, as at any node;
// at q = 0 the static evaluation, EXACT and proven, with no check status asked, no probe and no
// store; the table (the q-root only, below); the static evaluation e, its royal flags and its
// facts (the q-root evaluates even when its entry holds an evaluation, since it needs the facts
// and the flag); CHECK STATUS; then, not in check, stand pat - the node's first value, worth e
// exactly by Q's definition, so that a q-node not in check never reads a verdict, never asks the
// detector and never returns the "no turn searched" results of a node - a cut-off when e >=
// beta (LOWER, proven), no generator when there is no capture, else the capture turns under the
// quiescence scorer, each searched with q - 1 and the window (-beta, -max(alpha, best)),
// pulling while one may be left (the generator's bound() at C or above, the turn pulled at C or
// above) and the cap is not reached; in check, the evasions under the main search's scorer (the
// role Below, no hint band) over the full set - the candidate limit does not apply in
// quiescence - each searched with q - 1, and the verdicts and the budget rule of a node: an
// exhausted generator with no turn is mated (check status already known), a stopped one asks
// the detector under its budget, whose terminated proof of no turn is mated, whose witness is
// searched with q - 1, and failing both the static evaluation unproven. No hint is replayed and
// no hint band given in quiescence (a turn from the table would make Q depend on the table), and
// no null window is used inside it (the q-root takes the window its parent gives). The result is
// typed by node_result, as at any node, and the line runs through q-nodes.
// CHECK STATUS (6.1 step 3; G1b.md ruling 11; G1b-evaluator.md, "The royal flags"; G1b-cost.md
// ruling 1). flag_covers_check(s, scope) holds when relations were read (scope not NONE) and the
// rules are the defaults (spec 7.3: "Under the default rules it covers every R1 check"). Then a
// mover's royal flag (Evaluation::royal_attacked of the mover's colour) that reads false SPARES
// the call: the mover is not in check. In every other case in_check is asked. The flags only
// ever spare a call; they never say "in check".
// THE DEPTH BOUND. run() refuses a depth above kMaxPly - quiescence_turns (max_depth()), so that
// no q-node lies past kMaxPly and every mate score keeps its form.
// MATES AND THE GAME. Q leaves out the attacker's quiet turns, so a mate found through
// quiescence need not be the shortest. A proven mate claim holds of the game as a BOUND on the
// distance: a proven LOWER or EXACT mating score is a win in at most that many turns, a proven
// UPPER or EXACT mated score a loss in at most that many; an EXACT mate's distance is exact only
// of the tree with Q at its horizon. (With quiescence off the tree is full-width to its depth and
// the distance exact, as before.) The driver still ends deepening at a proven win or loss.
// THE TABLE AT THE HORIZON (6.1 steps 1 and 10). Only the q-root probes and stores; q-nodes
// below it compute Q with fewer turns left, another function of the position, and do neither.
// The probe is a node of depth 0's: at a q-root that is not a PV node, a usable entry cuts under
// the rules of THE TABLE. An entry of depth >= 1 cuts as a DEEPER CUT. A MATED verdict's entry
// cuts as a verdict (in check with turns left, Q is over every legal turn, so no legal turn is
// mated in Q too); a STALEMATE's entry does not hold of Q (a q-root not in check stands pat and
// reads no stalemate) and cuts only as a deeper cut, its claim of depth 1. The store: a mated
// verdict as any verdict (EXACT, proven, depth kMaxPly, no turn); every other result at depth
// 0, with the static evaluation in the entry and the best turn when a capture turn or an
// evasion beat the stand-pat (else no turn) - a hint for a later, deeper search, never for
// quiescence; the unproven fallback at depth 0, bound NONE, proven clear. A q-root whose probe
// found an entry of its key of depth 1 or more stores no depth-0 result (THE STORE WITHHELD):
// the table's own rule would let an EXACT store of the same generation replace the deeper entry
// and its turn. With quiescence off, depth 0 neither probes nor stores.
//
// THE DEPTH A CLAIM IS OF (G1c-heuristics, section 1; 6.3). PROVEN says a claim holds of a
// full-width value of the node to at least its depth. A heuristic either leaves turns unsearched,
// or searches a subtree shallower than the depth the node was asked for, or returns without
// searching. Each is made honest by one of three devices and nothing else:
//  - A SKIP ("A node skipped a turn", above): the node returns LOWER or NONE, never EXACT or
//    UPPER, and never proves a loss.
//  - A SHALLOWER RESULT: a result that comes from a search to less depth than its user needs
//    keeps its proven bit only in the half that proves a win or a loss for its own mover:
//    proves_win(r) is used as (v, LOWER, proven) and proves_loss(r) as (v, UPPER, proven).
//    Every other such result is used as NOT PROVEN, the distance halves of a mate claim included
//    (a mated score as LOWER, a mating score as UPPER, the other side of an EXACT mate), and a
//    mate score not proven is replaced by the clamp of its sign, bound NONE, as anywhere. A
//    stalemate verdict, though it holds at every depth, cannot be told from another 0 and is
//    used as not proven: weaker, never false. as_shallower() does this typing.
//    Why the two halves hold deeper (proof): a proven win for the mover at depth k is a mating
//    line every defending node of which was searched over every legal turn (a node that skipped
//    a turn never proves a loss) down to the mated node, whose verdict is the rules engine's; in
//    a tree of greater depth each defending node still has exactly those turns, each still
//    reaches a node at which the attacker has at least the turn it had, so the attacker's best
//    is at least as good, and the mate is still there: the win holds, as a LOWER bound, at every
//    depth. A proven loss is the same claim seen from the other side. The distance halves do not
//    hold: below Q's horizon a deeper tree can see a shorter mate (with quiescence_turns of 4 or
//    more: capture, the only evasion, capture, mate, three plies past the q-root, while one turn
//    deeper a quiet mate in one is seen), so an EXACT mate's distance, a mated LOWER and a
//    mating UPPER are claims of their own depth only.
//  - AN UNPROVEN CUT: a node that returns without searching a turn of its own returns (v, LOWER,
//    not proven), v no mate score, and stores nothing (NodeEnd::ReverseFutility, NullCut).
// THE RESULT'S DEPTH. Every return of a node (Search's node() and its q-node) leaves, as its last
// act, the depth its result honestly holds at (NodeReport::result_depth): the depth asked; the
// restored depth of a child that restored; the entry's depth at a table cut; the depth asked at a
// node that reduced itself, whose result is already typed by as_shallower. The caller reads it at
// once after the call. THE TAKE RULE (taken_result): a node takes a child's result as it is when
// its depth is at least the depth the node searched the child for, and as_shallower of it when
// less. Every take of a child's result goes through that rule, and a node that reduced itself
// returns as_shallower of its own result: those are the only two places the typing is made.
// With every switch of the heuristics off no result is of less depth than needed, and the rule
// takes every result as it is.
//
// THE HEURISTICS (5.3, NT4; 6.1 steps 3, 4, 6 and 8, NA3, NA4). SearchOptions holds one switch
// for each - history, killers, reverse futility, the null move, internal iterative reduction,
// late-move caps, late-move reductions, board-rank pruning - and every number they read, each a
// field with a named default, range-checked by the constructor (kHeuristicRanges) and held in
// the table's tag (tt.hpp, TableTag::HeuristicsTag) whether its switch is on or off. Every switch
// is on by default: each was built behind its switch, off, and the piece's last commit turned all
// eight on together (G1c-heuristics, ruling 1); plain() sets every one off.
// STATIC EVALUATION AT A NODE OF DEPTH 1 OR MORE (6.1 step 3). Such a node evaluates, through the
// search's Evaluator, only when a decision of the heuristics will read the evaluation or the check
// status there: it is not the root nor a PV node, its window holds no mate score, and reverse
// futility (at a depth up to rfp_depth) or the null move (from null_min_depth, not at a node a
// null move reached) is on; or its parent searched it reduced and asked it to restore its depth if
// in check. Its CHECK STATUS is asked only when it will be read, by the quiescence piece's rule
// (the mover's royal flag where flag_covers_check holds, else in_check), and counted apart
// (inner_checks_asked, inner_checks_spared). A child asked to restore learns its check status
// after the probe and before any table cut; in check, it is a node of the unreduced depth from
// there on. The entry such a node stores carries the evaluation (as a q-root's does) and it is
// never read from an entry: the node needs the flags, which only an evaluation gives. A verdict at
// such a node reuses a check status in_check gave; one the royal flag spared is asked of in_check
// at the verdict, so that every verdict takes its check status from the one function. The
// unproven fallback and the root's value when cut short reuse the evaluation. With every switch
// off, no node of depth 1 or more evaluates where the quiescence piece's did not.
// REVERSE FUTILITY (6.1 step 4; SearchOptions::reverse_futility, rfp_depth, rfp_margin). At a node
// of depth d, 1 <= d <= rfp_depth, that is not the root nor a PV node, whose window holds no mate
// score (THE MATE GUARD's extension: neither alpha nor beta), after the probe (a table cut comes
// first) and before the hint: with e the step-3 evaluation, when e - rfp_margin x d >= beta and the
// mover is not in check (its check status asked only then), the node returns (e - rfp_margin x d,
// LOWER, not proven), searches no turn, stores nothing and counts rfp_cuts (NodeEnd::
// ReverseFutility: AN UNPROVEN CUT). rfp_margin >= 0 and e <= kScoreClamp keep that value in beta ..
// kScoreClamp: never a mate score. The d read is the depth asked (the restored one at a child that
// restored). Its claim is weaker than any: an unproven LOWER bound clears the parent's upper_ok, so
// a proof through such a node is lost, never falsified.
// INTERNAL ITERATIVE REDUCTION (6.1 step 6; SearchOptions::iir, iir_min_depth). A node of depth d >=
// iir_min_depth that is not the root and has no hint - no table turn at all: none replayed whole and
// none for the band - SEARCHES AS A NODE OF DEPTH d - 1 (counted, iir_nodes; NodeReport::iir).
// The probe's depth test and reverse futility read d; from the generator on the node is a node of
// depth d - 1 in every rule: its children get d - 2, history's b reads d - 1, it stores at depth
// d - 1 with the proof as found (its entry is honest there), and it RETURNS as_shallower of its
// result (A SHALLOWER RESULT), whose depth (NodeReport::result_depth) is the d it was asked for. A
// node searched reduced by its parent that has no hint reduces again: the two add.
// LATE TURNS (6.1 step 8). A turn is QUIET when none of its sub-moves captures or promotes (read from
// its moves, so that a turn of the hint's band is classed right; en passant is a capture; castling and a
// jump are quiet unless they capture). A node counts the quiet turns it has searched, the replayed hint
// among them when it is quiet. The depth d these rules read is the depth the node searches at (one less
// at an IIR node, the restored one at a child that restored).
// LATE-MOVE CAPS (SearchOptions::late_move_caps, late_move_cap, late_move_cap_pv_factor). A node of
// depth d = 1 .. 4 that is not the root searches at most late_move_cap[d - 1] quiet turns,
// late_move_cap_pv_factor times that at a PV node (late_move_cap_of); from d = 5, and at the root (5.5:
// "At the root: every legal turn"), nothing is capped. The cap does not apply while the MATE GUARD holds
// (the node has searched no turn, or its best is a mated score). Once the node has searched its cap of
// quiet turns (counted, caps_reached), it reads r = layout.read(bound()) before each further pull, when
// bound() is an exact integer (at -infinity the generator is exhausted and nothing is left; at +infinity
// it goes on pulling). While r shows that a hinted sub-move may be left (r.hinted > 0), or no quiet move on
// an optional board and a capture (r.optional_quiet == 0 and r.capture), it pulls: a turn that is not
// quiet is searched; a quiet one is PASSED OVER, a SKIP (cap_skips), the guard read before each (where it
// holds, the turn is searched: caps_withheld_by_guard). Otherwise it STOPS (NodeEnd::LateMoveCap; a SKIP,
// counted once in cap_skips). Why the stop leaves no turn but quiet ones, non-candidates and, with BRANCHES
// LAST on, turns all of whose captures branch (proof, by WHAT A SUM TELLS): every turn not yet emitted sums at most bound(); a sum with fewer hinted sub-moves is
// below every sum with more, so r.hinted = 0 leaves no turn with a hinted sub-move; with r.hinted = 0 and
// r.optional_quiet = k >= 1 every turn left plays a quiet move on an optional board; with r.hinted = 0, k =
// 0 and no capture, every turn left with k = 0 has P <= r's P < C, so holds no capture or promotion: it is
// quiet. A turn left that captures and also plays a quiet move on an optional board (only with the
// candidate set off, or widened) is left unsearched by the stop: a skip, sound. So is, with BRANCHES LAST on, a
// turn left all of whose captures branch: they rank with the quiet moves, and no option of the capture band is
// left. Capped implies skipped: the node then returns LOWER or NONE and never proves a loss.
// THE NULL MOVE (6.1 step 4; SearchOptions::null_move, null_min_depth, null_base, null_divisor, null_min_pieces;
// null_move_applies(), null_move_depth(), null_move_pieces(), null_move_position()). At a node of depth d >=
// null_min_depth that is not the root nor a PV node, whose window holds no mate score (THE MATE GUARD's
// extension), that was not itself reached by a null move (NodeAsk::null_child, handed down one level only: never
// twice in a row), after reverse futility and before the hint: with e the step-3 evaluation, when e >= beta, the
// rules are the default rules (a ruling: the passed position's state recomputes which timelines are active by the
// count rule, which only the default rules make exact), some ACTIVE board (rulebook R2: a playable board on an
// active timeline, in the present or not) holds null_min_pieces or more pieces of the mover's that are not pawns
// (Pawn or Brawn; royals count: a ruling), and the mover is not in check (its check status asked only then), the
// node makes a NULL SEARCH. Its position is the one the check test builds: t5d::passed_multiverse (every active
// board in the present advanced unchanged), the opponent to move, built into a state under the node's rules; if that
// state cannot be built (its constructor throws) the node makes none (null_refused). The passed position is
// searched as a child at ply + 1 to depth max(d - 1 - R, 0), R = null_base + d / null_divisor (depth 0: a q-root),
// with the window (-beta, -beta + 1) and the child told it was reached by a null move (null_tries). THE NULL SEARCH
// IS NO TURN: its result never enters the node's tally or take(), its line is discarded, it is not among the turns
// searched, and no line holds it; A VERDICT IS NEVER READ FROM IT. Its worth w = -value: when w >= beta the node
// returns (beta if w is a mate score, else w; LOWER; not proven) with an empty line, stores nothing and counts
// null_cuts (NodeEnd::NullCut: AN UNPROVEN CUT); otherwise, when the null child's result proves a win for the
// opponent (proves_win: the mover is mated if it passes), the node sets THE MATE THREAT (mate_threats); and it goes
// on to the hint. If the node limit or the stop predicate cuts the null search short, the node is cut short as by
// any child (NodeEnd::Aborted, nothing searched, nothing stored). The null child's subtree stores in the table as
// any search does: its entries are true of the positions they are keyed by (a passed board equals its predecessor,
// which no legal turn makes, so only another null search probes them). With beta no mate score and v <= kScoreClamp
// (a value that is no mate score), the cut's value lies in beta .. kScoreClamp: never a mate score. Its claim is
// weaker than any: an unproven LOWER bound clears the parent's upper_ok, so a proof through such a node is lost,
// never falsified. The d read is the depth asked (the restored one at a child that restored), before any IIR.
// THE MATE THREAT (6.1 step 4). A node whose null search proves a win for the opponent sets NodeReport::mate_threat;
// so does a node at which the test seam SearchSeams::mate_threat answers true. Where it is set, no turn is reduced
// and none is skipped by board rank (caps stay: 6.1 step 4 names those two).
// LATE-MOVE REDUCTIONS (SearchOptions::lmr, lmr_min_depth, lmr_after, lmr_deep_depth, lmr_deep_after, lmr_r,
// lmr_deep_r, lmr_pv_less; late_move_reduction()). A QUIET turn that is not the node's first, at a node of depth
// d >= lmr_min_depth (the root and PV nodes included; the first turn is never reduced), after lmr_after turns
// of any kind have been searched there (the replayed hint included), with PVS on (with it off, a test seam, no
// turn is reduced), not under the mate guard and not where the mate threat is set: r = lmr_r, or lmr_deep_r at
// d >= lmr_deep_depth once lmr_deep_after turns have been searched (counted, lmr_reductions_deep); lmr_pv_less
// less at a PV node, never below 0. The REDUCED DEPTH is max(d - 1 - r, 1), so that the child is a node of the
// main search with a step 3; where that is not below d - 1 (r = 0 among them) the turn is not reduced: it is
// searched as any later turn and keeps its proof. A reduced turn (counted, lmr_reductions) is searched at the
// reduced depth with the null window (-a - 1, -a), a = max(alpha, best), the child asked to restore the
// unreduced depth d - 1 if it is in check (NodeAsk; "Static evaluation at a node of depth 1 or more": it learns
// its check status after the probe and before any table cut). Its result's depth (result_depth) is read at
// once:
//  - at least d - 1 (FULL: the child restored, or a deep enough entry cut it): the result is a full-depth
//    null-window one, and PVS's rule holds: searched again with (-beta, -a) when its worth w has a < w < beta;
//  - less (SHALLOWER) and w > a: searched again at d - 1 with the null window (counted, lmr_researches), then
//    as PVS does; only the last result is taken;
//  - shallower and w <= a: taken by the take rule, so as_shallower of it (A SHALLOWER RESULT), and the node's
//    UPPER and EXACT claims are then not proven.
// CUT SHORT: when the node limit or the stop predicate cuts a search of the turn short, and the result in hand
// before it was a shallower one (the reduced search itself, or its search again at d - 1), nothing of the turn
// is taken: it counts as not searched, and the node is cut short as by a first search cut short. Where the
// result in hand was a full-depth null-window one, PVS's rule holds as before (the null window's result taken).
// BOARD-RANK PRUNING (SearchOptions::rank_pruning, rank_after, rank_base, rank_min_moves). At a node that is not a
// PV node and not the root, once rank_after turns have been searched there (the replayed hint among them), not
// under the mate guard and not where the mate threat is set: a QUIET turn of rank_min_moves or more sub-moves is
// skipped (a SKIP; rank_skips) when the sum of its sub-moves' ranks is at least (rank_base + d) x the number of
// its sub-moves (d the depth the node searches at); where only the guard or the threat keeps it, it is searched
// (rank_withheld). A SUB-MOVE'S RANK is the number of options on the board it leaves that scored strictly higher
// under the node's scorer than the sub-move itself did, both as the generator was given them at its construction (so
// that history's updates in the node's subtree, which change a live score, change no rank: the review of commits 6 to
// 8, finding 8), leaving that board and the arrivals on it included among the options, each at 0 whatever NEUTRAL
// BOARDS gives it; a jump is one
// sub-move, ranked on the board it leaves ("the boards it moves on" read as the number of the turn's sub-moves: a
// ruling). HOW THE RANKS ARE KEPT: the generator asks its scorer for every option of every playable board once, at
// its construction (OptionScorer::leave and ::move); a scorer told to (record_scores) records each score it gives,
// by board, sorted on the first rank asked, so that a rank is one binary search (OptionScorer::rank). The copied
// generator scores every option after it has built its axes and before it queues anything, and a budget that stops
// it while it builds them stops it before any score is asked: so a scorer's record is either every option or none
// (OptionScorer::recorded), and a node whose record is empty skips nothing by rank.
//
// THE TWO STATEMENTS (G1c-heuristics, the design's section 1; proof). With every switch on, (i) no proven claim is
// false of the full-width value at the depth it is of; (ii) a node proves a loss only when every legal turn was
// searched, to the depth its claim is of or to a proven win for the reply, and nothing was skipped. A CLAIM is a
// result a node returns or an entry it stores; THE DEPTH IT IS OF is the result's depth (THE RESULT'S DEPTH,
// NodeReport::result_depth) for a returned result, the stored depth for an entry (a verdict's kMaxPly: every
// depth). The full-width value is RESULTS' at that depth, a DEEPER CUT making it a deeper tree's as THE TABLE says.
// Proof of (i), by induction on the order in which claims are made: a node makes its claims when it returns, after
// every claim of its subtree and after the entries it read were stored (by this search or by one THE TAG lets share
// the table: the same switches, numbers and horizon). Suppose every earlier proven claim true at its depth. A node of
// depth 1 or more ends in one of five ways:
//  1. Refused or cut short by the node limit or the stop predicate: it stores nothing and its parent uses none of
//     its result (THE SEARCH); the parent has then skipped a turn (below).
//  2. A table cut: the entry's claim, unchanged, of the entry's depth; true by the hypothesis. A child asked to
//     restore learns its check status before any cut, and in check needs an entry of the unreduced depth.
//  3. AN UNPROVEN CUT (reverse futility; the null move's cut): (v, LOWER, not proven), v no mate score, nothing
//     stored: no proven claim. The null search's nodes are nodes of the passed position, each held by this same
//     proof; none of their results reaches the node (THE NULL SEARCH IS NO TURN: never in the tally, take() or a
//     line, never read as a verdict), and the mate threat it may set only withholds two devices.
//  4. A verdict: the rules engine's (an exhausted generator over the full set, or the detector's terminated proof,
//     then in_check; the royal flag only spares a call), EXACT and proven at kMaxPly: true at every depth (a
//     stalemate's at every depth of 1 or more, THE TABLE).
//  5. It searched turns. Let d' be the depth it searches at (the depth asked; the restored one at a child that
//     restored; one less at an IIR node) and n = d' - 1 the depth it needs of each child. Every child's result r
//     goes through take() and so the take rule, with its depth k read at once after the call; r is true at k by the
//     hypothesis. If k >= n, r is taken as it is (k > n only at a deeper cut; a restored child's k is n). If k < n
//     (a reduced turn's shallower result), only proves_win(r) as LOWER and proves_loss(r) as UPPER stay proven, and
//     those hold at every depth from k (A SHALLOWER RESULT's proof), so at n; the rest prove nothing. So each result
//     as taken is true of its child at n or proves nothing. node_result() then proves LOWER only when a searched
//     turn whose worth equals the best is proven worth at least it (Tally::lower_support), so the full-width value
//     at d' is at least the best; UPPER only when no turn was skipped (the skip flag, below) and every turn searched
//     is proven worth at most the best (Tally::upper_ok), so every legal turn was searched and the value is at most
//     it; EXACT with both, or the half of an EXACT mate that RESULTS keeps. The result is true at d'. A node that is
//     no IIR node returns it of depth d' and stores it at d'. An IIR node stores it at d - 1 with the proof as found,
//     true there, and returns as_shallower of it of depth d: only the halves that hold deeper stay proven.
// THE SKIP FLAG keeps every UPPER and EXACT honest: every way a node leaves a legal turn unsearched sets it - the
// candidate set, a late-move cap's stop and each pass-over, a board-rank skip, a stopped or failed generator or an
// unfit layout, the one turn the detector or the turn finder gave, a child cut short (the node limit, the stop predicate, a search again cut
// short with a shallower result in hand: CUT SHORT) - and a node that skipped returns LOWER or NONE, its mated
// score unproven. An alpha-beta cut-off, a hint cut and a table cut are no skips: each returns LOWER or the entry's
// claim. A reduction leaves no turn unsearched: it searches it shallower, and the take rule types what it finds.
// Device by device, the rule that keeps (i):
//  - history and killers: the main scorer's order only. Which turns are left is not theirs to decide: the candidate
//    set's stop reads WHAT A SUM TELLS, which holds for any L, and the caps and the rank rule set the skip flag. The
//    horizon's value is Q, whose scorer reads neither (THE QUIESCENCE SCORER), so no full-width value depends on
//    them; a q-node in check orders its evasions by them, and its cap is a skip.
//  - branches last: the main scorer's order only, as history and killers are. It moves turns out of the candidate
//    set, behind the caps' stop and past the rank rule's bar, and each turn so left sets the skip flag as any other
//    there does; the root leaves a turn only where its generator stops or the search is cut short, a skip whatever
//    the order; and Q's scorer does not read it.
//  - reverse futility and the null move: an unproven cut (3.), under the guard's extension to the window (no mate
//    score at either edge), which keeps proofs, not claims.
//  - internal iterative reduction: the typing of a shallower result (5.: its entry at d - 1 as found, its return
//    as_shallower).
//  - late-move caps and board-rank pruning: the skip flag; a scorer whose record is empty skips nothing by rank.
//  - late-move reductions: the typing of a shallower result at the take (5.), a child in check restored to the full
//    depth (its result of depth n, taken as it is), a shallower result above alpha searched again at n, and CUT
//    SHORT (nothing of a turn taken whose result in hand was shallower; the node then skipped).
//  - neutral boards: the main scorer's order only, as history and killers are; the root takes every legal turn
//    whatever its order, and Q's scorer does not read them.
// Proof of (ii). A node proves a loss (proves_loss: a proven UPPER or EXACT mated score) in one of four ways, each
// of which meets (ii):
//  - a verdict of no legal turn: every legal turn, none, was searched, and nothing was skipped (the generator
//    exhausted over the full set, or the detector's terminated proof);
//  - a table cut on such an entry: by the hypothesis the node that stored it met (ii) at the entry's depth (THE
//    TABLE: "searched by this node, or by the node whose entry it used");
//  - node_result() at a node that searched turns: UPPER and EXACT are proven only with the skip flag clear and
//    upper_ok, and a node that skipped makes its mated score unproven NONE. So nothing was skipped, every legal turn
//    was searched, and every result as taken proves its turn worth at most the mated best: proves the reply's win
//    (proves_win). Such a result is of depth k >= n (searched to the depth the claim is of) or, of less, kept by
//    as_shallower's win half (searched to a proven win for the reply);
//  - an IIR node returning as_shallower of a loss proven at d - 1 by the third way: each turn was searched to a
//    proven win for the reply.
// Nothing else proves a loss: an unproven cut is a LOWER bound, the null search is never taken and no verdict is
// read from it, and as_shallower keeps a loss only where it was proven. THE MATE GUARD is what lets a node reach
// (ii) at all: while it has searched no turn or its best is a mated score, no cap, no rank skip and no reduction
// applies and the candidate limit widens, so a node all of whose turns are mated searches every one and can prove
// the loss. The mate threat withholds reductions and rank skips, which claims nothing. Neither statement says a
// proof is kept: one through a skipped turn, an unproven cut or the distance half of a shallower mate is lost,
// never falsified. Since both proofs go device by device, each device kept by its own rule whatever the others do,
// (i) and (ii) follow as well with any of the switches on, not only with all of them.

#ifndef FRACTAL_SEARCH_HPP
#define FRACTAL_SEARCH_HPP

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "fractal/evaluator.hpp"
#include "fractal/net.hpp"
#include "fractal/relations.hpp"
#include "fractal/tt.hpp"
#include "fractal/turn_finder.hpp"
#include "t5d/check.hpp"
#include "t5d/move.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/turngen.hpp"
#include "t5d/types.hpp"

namespace fractal {

// ==== A. Values (6.1 step 9, 6.3) ===================================================

using Value = int;

/// The deepest ply a node can be at: the most a search's depth in turns may be.
inline constexpr int kMaxPly = 255;
/// The mate constant: a side mated at ply p scores -(kMate - p).
inline constexpr Value kMate = kScoreClamp + kMaxPly + 1;  // 32,256
/// The least magnitude of a mate score: kScoreClamp + 1.
inline constexpr Value kMateLeast = kMate - kMaxPly;  // 32,001
/// Above every value a search returns: the open window's edges.
inline constexpr Value kInfinity = kMate + 1;
/// The most times a root asks its detector again (SearchOptions::root_detector_retries): with
/// both budgets doubled each time, forty doublings pass any budget a run can spend.
inline constexpr int kMaxRootDetectorRetries = 40;

/// The score of the side to move at a node at `ply` that is mated there.
constexpr Value mated_at(int ply) noexcept { return -(kMate - ply); }
/// The score, for the other side, of a mate delivered on the node at `ply`.
constexpr Value mating_at(int ply) noexcept { return kMate - ply; }
/// Whether `v` is a mate score: outside the evaluation's clamp.
constexpr bool is_mate_score(Value v) noexcept { return v >= kMateLeast || v <= -kMateLeast; }
/// Whether `v` is a mated score: a mate score against the side whose value it is.
constexpr bool is_mated_score(Value v) noexcept { return v <= -kMateLeast; }
/// A mate score's distance: the ply of the mated node, counted from the root.
constexpr int mate_distance(Value v) noexcept { return kMate - (v < 0 ? -v : v); }

/// What a result's value says of its node (header comment, "Results").
enum class Bound : std::uint8_t { None = 0, Lower, Upper, Exact };

const char* bound_name(Bound b) noexcept;

/// A search result: the value, its bound, and whether the claim is proven.
struct SearchResult {
  Value value = 0;
  Bound bound = Bound::None;
  bool proven = false;

  friend bool operator==(const SearchResult&, const SearchResult&) noexcept = default;
};

/// A proven win for the side to move: a mate score, positive, LOWER or EXACT, proven.
constexpr bool proves_win(const SearchResult& r) noexcept {
  return r.proven && r.value >= kMateLeast && (r.bound == Bound::Lower || r.bound == Bound::Exact);
}
/// A proven loss for the side to move: a mated score, UPPER or EXACT, proven.
constexpr bool proves_loss(const SearchResult& r) noexcept {
  return r.proven && r.value <= -kMateLeast && (r.bound == Bound::Upper || r.bound == Bound::Exact);
}

/// The result of a node that searched a turn to the end, under the proof rules (header comment,
/// "Results"): its best value, its window, whether it skipped a turn, whether a searched turn
/// worth `best` is proven worth at least that (`lower_support`), and whether every searched turn
/// is proven worth at most its value (`upper_ok`). Search::node returns it; a test holds it to
/// the rules case by case.
SearchResult node_result(Value best, Value alpha, Value beta, bool skipped, bool lower_support, bool upper_ok) noexcept;

/// A SHALLOWER RESULT typed for a user that needs more depth than it is of (header comment, "The
/// depth a claim is of"): proves_win(r) as (v, LOWER, proven); proves_loss(r) as (v, UPPER,
/// proven); anything else not proven, its bound kept, and a mate score among them replaced by the
/// clamp of its sign, bound NONE (an unproven score is never a mate).
SearchResult as_shallower(const SearchResult& r) noexcept;

/// THE TAKE RULE: the result of a child, `r`, whose result is of `result_depth` (the callee's
/// last act leaves it: Search's result depth), as a node that needs it of `needed` depth takes it
/// - r itself when result_depth >= needed, else as_shallower(r). Every take of a child's result
/// goes through it; a node that reduced itself returns as_shallower of its own result.
SearchResult taken_result(const SearchResult& r, int result_depth, int needed) noexcept;

// ==== B. Ordering values and option scores (5.3) ====================================

/// The ordering values and their ranks, by t5d::index_of(kind) (header comment).
struct OrderingValues {
  std::array<int, t5d::kPieceKindCount> value{};
  std::array<int, t5d::kPieceKindCount> rank{};

  friend bool operator==(const OrderingValues&, const OrderingValues&) noexcept = default;
};

/// The ordering values of `net` (NT4). Throws std::logic_error for a net not validated.
OrderingValues ordering_values(const Net& net);

/// Quiet ranks per band with killers and history both off, and always in the quiescence scorer
/// (header comment, "Killers and history"): every quiet move ranks 0.
inline constexpr int kQuietLevels = 1;
/// The main scorer's quiet levels L (header comment, "Killers and history"): 1 with killers and
/// history both off (`on` false), else 2 x history_max + 3.
constexpr int quiet_levels(bool on, int history_max) noexcept { return on ? 2 * history_max + 3 : kQuietLevels; }

/// HISTORY's table (header comment, "Killers and history"): one int16_t cell for each colour,
/// piece kind, destination square and whether the move leaves its board.
class HistoryTable {
 public:
  static constexpr std::size_t kCells = std::size_t{2} * t5d::kPieceKindCount * 64 * 2;

  /// The cell of sub-move `m` of `mover`'s: by the mover's colour, the moving piece's kind as it
  /// stood (Move::piece, before any promotion), the destination square (Move::to_square) and
  /// Move::jump(). kCells for a move with no destination square on a board (none is generated).
  static std::size_t index(t5d::Colour mover, const t5d::Move& m) noexcept;
  /// One update of a value `h` in -history_max .. history_max by `delta` (b for the cutting
  /// turn, -b for the turns before it; |delta| <= history_max): h + delta - h x |delta| /
  /// history_max, in int32_t with C++'s division (it truncates toward zero). The result stays in
  /// -history_max .. history_max.
  static int updated(int h, int delta, int history_max) noexcept;

  /// The value of `m`'s cell (0 for kCells).
  int value(t5d::Colour mover, const t5d::Move& m) const noexcept;
  /// `m`'s cell updated by `delta` (updated()).
  void update(t5d::Colour mover, const t5d::Move& m, int delta, int history_max) noexcept;
  /// Every cell to 0.
  void clear() noexcept { cells_.fill(0); }
  /// Every cell, in index() order (for the tests).
  const std::array<std::int16_t, kCells>& cells() const noexcept { return cells_; }

  friend bool operator==(const HistoryTable&, const HistoryTable&) noexcept = default;

 private:
  std::array<std::int16_t, kCells> cells_{};
};

/// The most sub-moves a killer keeps (SearchOptions::killer_moves' bound: the array's).
inline constexpr int kMaxKillerMoves = 8;

/// One ply's KILLERS (header comment, "Killers and history"): the last two distinct quiet turns that
/// reached beta at that ply, each held as its first `keep` sub-moves.
struct KillerSlots {
  struct Killer {
    std::array<t5d::Move, kMaxKillerMoves> moves{};
    int held = 0;  // the sub-moves held; 0: no killer

    /// Whether `m` equals (Move's ==) one of the sub-moves held.
    bool holds(const t5d::Move& m) const noexcept;
    /// The same sub-moves held, in the same order.
    friend bool operator==(const Killer& a, const Killer& b) noexcept;
  };
  Killer first;   // the most recent
  Killer second;

  /// Records the quiet turn `turn` that reached beta, as its first `keep` (1 .. kMaxKillerMoves)
  /// sub-moves in its order: equal to the first killer, nothing changes; else the first becomes the
  /// second and the turn the first. An empty turn records nothing.
  void record(std::span<const t5d::Move> turn, int keep) noexcept;
  /// 2 when `m` equals a held sub-move of the first killer, else 1 for the second's, else 0.
  int rank_of(const t5d::Move& m) const noexcept;
  void clear() noexcept { *this = KillerSlots{}; }

  friend bool operator==(const KillerSlots&, const KillerSlots&) noexcept = default;
};

/// NEUTRAL BOARDS (header comment): which of a turn's boards that no piece moves from score the neutral score.
struct NeutralBoards {
  bool landing = false;   // a mandatory board a jump lands on
  bool optional = false;  // an optional board left, or landed on

  friend bool operator==(const NeutralBoards&, const NeutralBoards&) noexcept = default;
};

/// What the main scorer ranks quiet moves by (header comment, "Killers and history"): L, history's
/// table and bound (null: history off, every quiet move h = 0), the node's ply's killers (null:
/// killers off), and a counter of the options it scores as killer sub-moves (may be null); and the
/// boards it gives the neutral score (none by default).
struct QuietOrder {
  int levels = kQuietLevels;
  int history_max = 1;
  const HistoryTable* history = nullptr;
  const KillerSlots* killers = nullptr;
  std::uint64_t* killer_hits = nullptr;
  NeutralBoards neutral;
};
/// The most sub-moves a hint holds (6, the table's "up to three sub-moves").
inline constexpr int kMaxHintMoves = 3;
/// The largest capture key: victim slot 12, attacker slot 11.
inline constexpr int kMaxCaptureKey = 12 * 12 + 11;  // 155
/// The largest magnitude a sum may reach: every integer up to it is a double, exactly.
inline constexpr std::int64_t kExactLimit = std::int64_t{1} << 53;

/// What a turn's sum tells (header comment, "What a sum tells"). With BRANCHES LAST on, a branching sub-move
/// that does not promote reads as a quiet move, whatever it captures.
struct SumReading {
  int hinted = 0;          // hinted sub-moves it holds
  int optional_quiet = 0;  // quiet moves on optional boards it plays
  bool capture = false;    // it holds a capture or a promotion

  friend bool operator==(const SumReading&, const SumReading&) noexcept = default;
};

/// The bands for a position of `boards` playable boards (header comment, "Option scores").
struct BandLayout {
  int boards = 0;
  int quiet_levels = kQuietLevels;
  int hint_moves = 0;          // min(boards, kMaxHintMoves)
  std::int64_t capture = 0;    // C
  std::int64_t optional = 0;   // O
  std::int64_t hint = 0;       // H

  /// The layout, or nullopt if `boards` < 1, `quiet_levels` < 1, or the sums would not stay
  /// within kExactLimit.
  static std::optional<BandLayout> make(int boards, int quiet_levels = kQuietLevels) noexcept;

  /// The reading of the sum of one option score per board (exact; header comment).
  SumReading read(std::int64_t sum) const noexcept;

  friend bool operator==(const BandLayout&, const BandLayout&) noexcept = default;
};

/// The integer a double holds, if it is a finite integer within kExactLimit; else nullopt.
std::optional<std::int64_t> exact_integer(double x) noexcept;

/// Where a scorer serves (header comment): the root, or a node below it, which score alike;
/// or the capture search (QUIESCENCE, 6.2), which has bands of its own (header comment, "The
/// quiescence scorer") and is made by its own constructor.
enum class ScoreRole : std::uint8_t { Root = 0, Below, Quiescence };

/// A square of one board: its timeline, half-turn and square.
struct SquareAt {
  std::int32_t timeline = 0;
  std::int32_t half_turn = 0;
  std::int8_t square = t5d::kNoSquare;

  friend auto operator<=>(const SquareAt&, const SquareAt&) noexcept = default;
};

/// Where the piece a capturing move takes stands (header comment, "The exchange test"): the
/// move's destination (to_timeline, to_half_turn, to_square), or, for en passant, the captured
/// pawn's square (aux_square) on that board, as RelationFact has it.
SquareAt capture_victim(const t5d::Move& m) noexcept;

/// The pieces of one colour that an enemy relation defends, read from a turn start's facts
/// (header comment, "The exchange test").
struct DefendedSquares {
  /// No defence was read (the scope is ATTACKS ALONE or NONE): every victim is taken as
  /// defended.
  bool all = false;
  /// Where a defence fact of the colour's has its victim, on a head board (a passed copy
  /// counting as its head): sorted, each once.
  std::vector<SquareAt> squares;

  bool defended(const SquareAt& at) const noexcept;
};

/// The squares of `colour`'s pieces that a relation of `colour`'s own defends, from `facts`,
/// a turn start's facts read under `scope`: every fact that is a defence, whose attacker is of
/// `colour` and whose victim stands on a head board (relations.hpp, is_input). Under ATTACKS
/// ALONE and NONE, `all`. Throws std::invalid_argument for a scope that is none of the three.
DefendedSquares defended_squares(std::span<const RelationFact> facts, t5d::Colour colour, RelationScope scope);

/// The exchange test (6.2; header comment): whether the capture `m` qualifies for the capture
/// band - with `exchange_test` off, always; else when its victim's ordering value is at least
/// its attacker's (the moving piece before any promotion), or `defended` does not hold the
/// victim's square (capture_victim). False for a move that captures nothing.
bool capture_qualifies(const t5d::Move& m, const OrderingValues& ordering, const DefendedSquares& defended,
                       bool exchange_test) noexcept;

/// The search's scorer (header comment, "Option scores"), for one turn start. It keeps a
/// reference to the state and to the ordering values, which must outlive it.
class OptionScorer final : public t5d::TurnScorer {
 public:
  /// The scorer of the main search (`role` Root or Below). `hint`: the packed sub-moves of the
  /// band (header comment), at most kMaxHintMoves; an option move is hinted when it matches
  /// one. `order`: what quiet moves rank by (killers and history), copied; none, every quiet
  /// rank 0 and L = 1. `branches_last`: BRANCHES LAST on (header comment), whatever the role.
  /// Throws std::invalid_argument for more hinted moves, for the role
  /// Quiescence, or for an order whose levels are not 1 and not 2 x history_max + 3.
  OptionScorer(const t5d::GameState& turn_start, const OrderingValues& ordering, ScoreRole role,
               std::span<const PackedMove> hint = {}, std::optional<QuietOrder> order = std::nullopt,
               bool branches_last = false);
  /// The QUIESCENCE SCORER (role Quiescence; header comment, "The quiescence scorer"), never
  /// with a hint. `moves`: the pseudo-legal moves of `turn_start` in t5d::generate_moves' order
  /// (the node's list, which t5d::count_moves leaves in its scratch); the scorer copies what it
  /// needs from them - each mandatory board's designated quiet move and the best promotion
  /// kind of each promoting move - and keeps no reference to them. `defended`: the squares of
  /// the mover's opponent that the opponent defends (defended_squares), taken as its own.
  /// `exchange_test`: SearchOptions::exchange_test.
  OptionScorer(const t5d::GameState& turn_start, const OrderingValues& ordering, std::span<const t5d::Move> moves,
               DefendedSquares defended, bool exchange_test);

  /// Whether the position's sums fit (BandLayout::make); a scorer that does not fit scores
  /// nothing, and its score functions throw std::logic_error.
  bool fits() const noexcept { return layout_.has_value(); }
  const BandLayout& layout() const;
  ScoreRole role() const noexcept { return role_; }

  /// The integer scores (header comment).
  std::int64_t leave_score(int timeline) const;
  std::int64_t move_score(const t5d::Move& m, int timeline) const;

  /// The same, as the generator takes them: integers a double holds exactly.
  double leave(int timeline) const override;
  double move(const t5d::Move& m, int timeline) const override;

  /// Whether the board of `timeline` is one of the mover's optional boards.
  bool optional_board(int timeline) const noexcept;
  /// The capture key of a capturing or promoting move (0..kMaxCaptureKey).
  int capture_key(const t5d::Move& m) const noexcept;

  /// The neutral score N of this position's layout (header comment, "Neutral boards"), whatever the switches.
  std::int64_t neutral_score() const noexcept;

  /// The quiescence scorer's readings (role Quiescence; nullopt and false under the others).
  /// The designated quiet move of the mandatory board of `timeline`: the first move of that
  /// board in generate_moves' order that neither captures nor promotes; nullopt for an
  /// optional board or a board with no such move.
  std::optional<t5d::Move> designated(int timeline) const;
  /// Whether `m`, a promoting move, promotes to the best kind its square allows: the highest
  /// ordering value among the promotions of the same move, the first in generate_moves' order
  /// among equals (the J6 twin of a promoting jump reads as the jump).
  bool best_promotion(const t5d::Move& m) const noexcept;
  /// The exchange test of a capture, with the scorer's defended squares and switch.
  bool qualifies(const t5d::Move& m) const noexcept;

  /// Whether `m` ranks last of the quiet moves under this scorer (header comment, "Branches last"): it was made
  /// with `branches_last`, and `m` branches and does not promote. Never in the quiescence scorer.
  bool ranks_last(const t5d::Move& m) const noexcept { return branches_last_ && m.branching() && !m.promotes(); }

  /// A quiet move's rank within its band, 0 .. L - 1 (header comment, "Killers and history"):
  /// always 0 in the quiescence scorer, without an order, and for a move that ranks last.
  int quiet_rank(const t5d::Move& m) const noexcept;

  /// Board-rank pruning (header comment, "Board-rank pruning"): from now on, each score the generator asks
  /// (leave, move) is recorded by the board of its axis. Called before the scorer is given to a generator.
  void record_scores() noexcept { record_ = true; }
  /// Whether scores were recorded: every option of every playable board, or none (header comment).
  bool recorded() const noexcept { return !scores_.empty(); }
  /// A sub-move's RANK: the number of recorded options of the board it leaves (m.from_timeline) that scored
  /// strictly higher than it did (its recorded score; a sub-move the record does not hold is scored as move_score
  /// gives it, no killer hit counted). 0 with no record.
  int rank(const t5d::Move& m) const;

 private:
  bool hinted(const t5d::Move& m) const noexcept;
  /// Whether the board of `timeline`, left or (`landing`) landed on by a jump, scores the neutral score.
  bool neutral_board(int timeline, bool landing) const noexcept;
  std::int64_t quiescence_move_score(const t5d::Move& m, int timeline) const;

  const t5d::GameState& state_;
  const OrderingValues& ordering_;
  ScoreRole role_;
  std::vector<PackedMove> hint_;
  std::optional<QuietOrder> order_;
  bool branches_last_ = false;
  std::optional<BandLayout> layout_;
  // The quiescence scorer's own: each mandatory board's designated move (by ascending
  // timeline), the best promotion of each promoting move (its kBranching flag cleared), the
  // defended squares and the switch.
  std::vector<std::pair<int, t5d::Move>> designated_;
  std::vector<t5d::Move> best_promotions_;
  DefendedSquares defended_;
  bool exchange_test_ = true;
  // Board-rank pruning's record: each board's scores as the generator asked them (written only by leave() and
  // move(), the generator's calls, while record_ is set), sorted on the first rank asked.
  bool record_ = false;
  mutable std::vector<std::pair<int, std::vector<std::int64_t>>> scores_;
  // Each move's score as the generator was given it on the board it leaves (the same calls), for its own rank: sorted
  // on the first rank asked by a key of the move that two different moves never share (every member Move's == compares),
  // stably, so that one binary search finds a move's first record.
  mutable std::vector<std::pair<t5d::Move, std::int64_t>> move_scores_;
  mutable bool sorted_ = false;
  void record(int timeline, std::int64_t score) const;
  int quiet_rank_counted(const t5d::Move& m, bool count) const noexcept;
  std::int64_t move_score_counted(const t5d::Move& m, int timeline, bool count) const;
};

// ==== C. The search's options, counters and hooks ===================================

/// When a node whose generator yielded no turn asks the turn finder (SearchOptions::turn_finder).
enum class TurnFinderUse : std::uint8_t {
  Off = 0,         // never
  AfterDetector,   // when the detector's first call stopped: at the root, before it is asked again
  BeforeDetector,  // first; the detector is asked only when the finder answered nothing
};

const char* turn_finder_use_name(TurnFinderUse u) noexcept;

/// What a search may spend and how it searches (header comment).
struct SearchOptions {
  /// Generator nodes each generator may spend, on top of the position's move count (5.4); at
  /// least 1.
  std::uint64_t generator_nodes = 100000;
  /// The most positions a generator may hold at once (5.4; SearchBudget::max_stored).
  std::size_t generator_stored = 100000;
  /// Nodes the depth-first detector may spend, when a generator yielded no turn (5.4).
  std::uint64_t detector_nodes = 100000;
  /// The most positions the detector may hold at once (SearchBudget::max_stored).
  std::size_t detector_stored = 100000;
  /// How often the root asks its detector again, both budgets doubled each time, when its node
  /// or positions budget stopped it (header comment, "The budget rule"): 0 to
  /// kMaxRootDetectorRetries, which is the default and the rule as first built. A root whose
  /// retries run out with no answer has found no turn and proved none absent: it takes the
  /// unproven evaluation, as any node whose detector stopped does, and the outcome carries no
  /// turn and is not marked stopped. Self-play sets a small number, so that no game can wait
  /// on one root for an unbounded time and each game stays a function of its seed and
  /// settings (spec 9.2, ND7). It is in the table's tag with the four budgets.
  int root_detector_retries = kMaxRootDetectorRetries;
  /// The turn finder (turn_finder.hpp; header comment, "The turn finder"): whether a node whose
  /// generator yielded no turn asks it, before the detector or once the detector has stopped; the
  /// dead ends its clause search may meet, in each of the two steps that ask it (conflicts and turns
  /// played, together; 0: both are left out); and the nodes its generator may spend, on top of the position's move count (at least 1; it
  /// may hold generator_stored positions). AFTER the detector by default, by the owner's ruling of 1 January
  /// 2027; OFF: the budget rule as spec 5.4 words it. All three are in the table's tag.
  TurnFinderUse turn_finder = TurnFinderUse::AfterDetector;
  std::uint64_t turn_finder_conflicts = kFinderConflicts;
  std::uint64_t turn_finder_nodes = 10000;
  /// Generator nodes a Q-NODE's generator may spend, on top of the position's move count, in check
  /// or not; 0, the default: generator_nodes, as every other node's. In the table's tag.
  std::uint64_t quiescence_generator_nodes = 0;
  /// "Mandatory boards only" below the root (5.5). Off: the full set everywhere.
  bool candidate_limit = true;
  /// The most nodes the search enters; none, no limit.
  std::optional<std::uint64_t> node_limit;
  /// The evaluator's content cache, in entries, and its options (path, scope, counting).
  std::size_t eval_cache = 4096;
  EvaluatorOptions evaluator;
  /// The transposition table's entries (6, NA2), when the search makes its own; 0: no table,
  /// no probe and no store (the root's own hint is still replayed).
  std::size_t table_entries = std::size_t{1} << 18;
  /// A whole hint is replayed and searched first (6.1 step 5); off, every hint goes to the
  /// scorer's band. NT3's switch.
  bool hint_replay = true;
  /// Aspiration (NA1): the window's half-width around the last iteration's value (0: off),
  /// the first iteration that uses it, and how many times a side is widened before it opens.
  Value aspiration_delta = 50;
  int aspiration_depth = 4;
  int aspiration_widenings = 4;
  /// run() starts a new generation of the table (tt.hpp: what replacement reads). Off for
  /// the threads of one search over one shared table: the generation is a plain byte that no
  /// thread may write while another uses the table, so the table's owner advances it once
  /// (TranspositionTable::new_search) before any thread runs. It shapes no value.
  bool new_generation = true;
  /// Test seams, not switches of play. `deepen` off: one search at the depth asked, the whole
  /// line for a window. `pvs` off: every turn searched with (-beta, -max(alpha, best)).
  bool deepen = true;
  bool pvs = true;
  /// Quiescence (6.2, NA5; header comment, "The quiescence scorer" and "The exchange test"):
  /// the turns a q-node at the horizon has left (0: off, the horizon is the static evaluation;
  /// 0 .. kMaxQuiescence); the most capture turns a q-node not in check searches (0: no cap, a
  /// test seam); the most evasions one in check searches (0: no cap, a test seam); and the
  /// exchange test (off: every capture qualifies; arm NX1's switch). Each is in the table's tag.
  int quiescence_turns = 2;
  int quiescence_captures = 8;
  int quiescence_evasions = 4;
  bool exchange_test = true;

  /// BRANCHES LAST (5.3, NT3; header comment): a sub-move that makes a new timeline and does not promote ranks
  /// last of the quiet moves, whatever it captures - at the root; and at every other node whose turns the main
  /// scorer orders. Arm NX37 in its wider form, its two halves apart (docs/gates/G1c-turn-order.md). Both are off
  /// in plain() and under set_heuristics(false), and both are in the table's tag.
  bool branches_last_root = true;
  bool branches_last_below = true;

  /// NEUTRAL BOARDS (5.3, NT3; header comment): the neutral score in place of 0 for a mandatory board that a jump
  /// lands on, and for an optional board that no piece moves from (docs/gates/G1c-travel-and-checks.md). Both are off
  /// in plain() and under set_heuristics(false), and both are in the table's tag.
  bool neutral_landing = true;
  bool neutral_optional = true;

  /// THE ROOT'S MATE CHECK (5.4, 6.3; header comment; docs/gates/G1c-mate-check.md): before the first iteration,
  /// whether one move that is a legal turn by itself mates. Off in plain() and under set_heuristics(false). Neither
  /// the switch nor its numbers are in the table's tag: the helper threads search with it off over the same table.
  bool root_mate_check = true;
  /// What the detector may spend on each move that gives check, in nodes (at least 1) and in positions held, and what
  /// the whole check may spend: one a move played, and what the detector spent (at least 1).
  std::uint64_t root_mate_nodes = 10000;
  std::size_t root_mate_stored = 100000;
  std::uint64_t root_mate_total = 100000;

  /// The heuristics (5.3, NT4; 6.1 steps 3, 4, 6 and 8, NA3, NA4; header comment, "The
  /// heuristics"). One switch each, every one ON by default since the piece's last commit turned
  /// all eight on together; with every switch off (plain(), set_heuristics(false)) the search is
  /// the quiescence piece's, node for node.
  bool history = true;
  bool killers = true;
  bool reverse_futility = true;
  bool null_move = true;
  bool iir = true;
  bool late_move_caps = true;
  bool lmr = true;
  bool rank_pruning = true;
  /// Their numbers (6.1: "Every number in this list is a starting value ... set at G1 and tuned
  /// at G3"): the spec's where it gives one, else the session's own (the fourth delegate's
  /// decision). Each is range-checked (Search's constructor throws std::invalid_argument) and
  /// held in the table's tag, whether or not its switch is on. Ranges are kHeuristicRanges'.
  int history_max = 16384;        // history's bound: values in -history_max .. history_max
  int killer_moves = 4;           // the sub-moves a killer keeps (at most kMaxKillerMoves)
  int rfp_depth = 4;              // reverse futility at depth 1 .. rfp_depth (0: never)
  Value rfp_margin = 120;         // its margin a turn of depth, in score units
  int null_min_depth = 3;         // the null move from this depth (the spec's d >= 3)
  int null_base = 2;              // R = null_base + d / null_divisor (the spec's 2 + d / 4)
  int null_divisor = 4;
  int null_min_pieces = 2;        // pieces of the mover's, not pawns, on some active board
  int iir_min_depth = 4;          // internal iterative reduction from this depth (the spec's 4)
  std::array<int, 4> late_move_cap{20, 32, 44, 56};  // quiet turns searched at d = 1 .. 4
  int late_move_cap_pv_factor = 4;  // times that at a PV node
  int rank_after = 12;            // board-rank pruning after this many turns searched
  int rank_base = 6;              // a quiet turn skipped when its ranks sum >= (rank_base + d) x sub-moves
  int rank_min_moves = 2;         // ... and it has at least this many sub-moves
  int lmr_min_depth = 3;          // late-move reductions from this depth
  int lmr_after = 4;              // ... after this many turns searched
  int lmr_deep_depth = 6;         // the deeper reduction from this depth
  int lmr_deep_after = 12;        // ... after this many turns searched
  int lmr_r = 1;                  // the reduction, in turns
  int lmr_deep_r = 2;             // the deeper reduction
  int lmr_pv_less = 1;            // less at a PV node, never below 0

  /// The first piece's search, node for node: no table, no deepening, no aspiration, no PVS,
  /// no quiescence, no heuristic, no turn finder.
  static SearchOptions plain() {
    SearchOptions o;
    o.table_entries = 0;
    o.aspiration_delta = 0;
    o.deepen = false;
    o.pvs = false;
    o.quiescence_turns = 0;
    o.turn_finder = TurnFinderUse::Off;
    o.set_heuristics(false);
    return o;
  }

  /// Every switch of the heuristics piece, the order's four (BRANCHES LAST, NEUTRAL BOARDS) and the root's
  /// mate check, set to `on` (fractal-searchcheck's --heuristics off, and the tests); the numbers are left as
  /// they are.
  void set_heuristics(bool on) noexcept {
    root_mate_check = on;
    branches_last_root = on;
    branches_last_below = on;
    neutral_landing = on;
    neutral_optional = on;
    history = on;
    killers = on;
    reverse_futility = on;
    null_move = on;
    iir = on;
    late_move_caps = on;
    lmr = on;
    rank_pruning = on;
  }
};

/// One number's range (SearchOptions, the heuristics' numbers): `least` to `most`, both
/// accepted.
struct HeuristicRange {
  const char* name;
  int least;
  int most;
};

/// The range of every number of the heuristics piece, in the order SearchOptions declares them
/// (late_move_cap's four elements share one row): the ranges check_options() holds them to.
inline constexpr HeuristicRange kHeuristicRanges[] = {
    {"history_max", 1, 16384},
    {"killer_moves", 1, kMaxKillerMoves},
    {"rfp_depth", 0, kMaxPly},
    {"rfp_margin", 0, kScoreClamp},
    {"null_min_depth", 1, kMaxPly},
    {"null_base", 0, kMaxPly},
    {"null_divisor", 1, kMaxPly},
    {"null_min_pieces", 0, 64},
    {"iir_min_depth", 2, kMaxPly},
    {"late_move_cap", 1, 1000000},
    {"late_move_cap_pv_factor", 1, 1000},
    {"rank_after", 0, 1000000},
    {"rank_base", 0, 1000000},
    {"rank_min_moves", 1, 64},
    {"lmr_min_depth", 3, kMaxPly},
    {"lmr_after", 1, 1000000},
    {"lmr_deep_depth", 3, kMaxPly},
    {"lmr_deep_after", 1, 1000000},
    {"lmr_r", 0, kMaxPly},
    {"lmr_deep_r", 0, kMaxPly},
    {"lmr_pv_less", 0, kMaxPly},
};

/// Whether reverse futility may cut at a node (header comment, "Reverse futility"), before its
/// evaluation and check status are read: the switch on, not the root (`ply` 0), not a PV node, a
/// depth of 1 to rfp_depth, and neither `alpha` nor `beta` a mate score.
bool reverse_futility_applies(const SearchOptions& o, int ply, bool pv, int depth, Value alpha, Value beta) noexcept;
/// The value reverse futility returns at a node of `depth` whose evaluation is `e`: e - rfp_margin x
/// depth (it cuts when that reaches beta and the mover is not in check).
constexpr Value reverse_futility_value(const SearchOptions& o, int depth, Value e) noexcept { return e - o.rfp_margin * depth; }
/// Whether a node reduces itself (header comment, "Internal iterative reduction"): the switch on, not the
/// root (`ply` 0), a depth of iir_min_depth or more, and no table turn at all (`hint`: one replayed whole
/// or one for the band).
bool internal_iterative_reduction_applies(const SearchOptions& o, int ply, int depth, bool hint) noexcept;
/// The late-move cap of a node (header comment, "Late-move caps"): the most quiet turns it searches while
/// the mate guard does not hold - late_move_cap[depth - 1], late_move_cap_pv_factor times that at a PV
/// node - with the switch on, not at the root (`ply` 0), at a depth of 1 to 4; 0, no cap (from depth 5,
/// at the root, the switch off). `depth` is the depth the node searches at.
std::uint64_t late_move_cap_of(const SearchOptions& o, int ply, bool pv, int depth) noexcept;
/// A late-move reduction (header comment, "Late-move reductions"): the depth a turn is searched at, -1 when it is
/// not reduced; and whether the deeper reduction gave it.
struct LateMoveReduction {
  int depth = -1;
  bool deep = false;
};
/// The reduction of a turn at a node of `depth` (the depth it searches at) that has searched `searched` turns: the
/// switch and PVS on, a `quiet` turn, not the first, depth >= lmr_min_depth, searched >= lmr_after, not under the
/// mate `guard` (no turn searched, or the best a mated score) nor the mate `threat`; r = lmr_r, or lmr_deep_r at
/// depth >= lmr_deep_depth with searched >= lmr_deep_after, lmr_pv_less less at a `pv` node, never below 0; the
/// reduced depth max(depth - 1 - r, 1) when that is below depth - 1, else not reduced.
LateMoveReduction late_move_reduction(const SearchOptions& o, bool pv, int depth, std::uint64_t searched, bool quiet, bool guard,
                                      bool threat) noexcept;
/// Whether the null move may be tried at a node (header comment, "The null move"), before its evaluation, its check
/// status and its position are read: the switch on, not the root (`ply` 0), not a PV node, a depth of null_min_depth
/// or more, a node not itself reached by a null move (`null_child`: never twice in a row), and neither `alpha` nor
/// `beta` a mate score.
bool null_move_applies(const SearchOptions& o, int ply, bool pv, int depth, Value alpha, Value beta, bool null_child) noexcept;
/// The depth the null search of a node of `depth` is made to: max(depth - 1 - R, 0), R = null_base + depth /
/// null_divisor (integer division).
int null_move_depth(const SearchOptions& o, int depth) noexcept;
/// The null move's piece condition: some ACTIVE board of `s` (a playable board on an active timeline, in the present or
/// not: rulebook R2) holds at least `least` pieces of the mover's that are not pawns (Pawn or Brawn; royals count).
bool null_move_pieces(const t5d::GameState& s, int least) noexcept;
/// Whether the null move may be made from the position `s` itself: its rules are the default rules, and the piece
/// condition holds with null_min_pieces.
bool null_move_position_allowed(const SearchOptions& o, const t5d::GameState& s) noexcept;
/// The null move's PASSED POSITION of the turn start `s` (header comment, "The null move"): t5d::passed_multiverse(s)
/// - every active board in the present advanced unchanged - with the opponent to move, built into a state under
/// s.rules(); nullopt when that state cannot be built (its constructor threw).
std::optional<t5d::GameState> null_move_position(const t5d::GameState& s);

/// The most turns SearchOptions::quiescence_turns may give a q-node (0, 2 and 4 in play).
inline constexpr int kMaxQuiescence = 8;

/// What a search did, from its start.
struct SearchCounters {
  std::uint64_t nodes = 0;                // nodes entered
  std::uint64_t leaves = 0;               // nodes at depth 0
  std::uint64_t evaluations = 0;          // static evaluations asked of the evaluator
  std::uint64_t generators_built = 0;
  std::uint64_t generators_exhausted = 0;
  std::uint64_t generators_stopped = 0;   // by their budget: the three below, summed
  std::uint64_t generators_stopped_by_nodes = 0;
  std::uint64_t generators_stopped_by_positions = 0;
  std::uint64_t generators_stopped_by_memory = 0;  // the ceiling in bytes: never meant to bind
  std::uint64_t generators_failed = 0;    // threw, in construction or in next()
  /// What the generators spent (those that did not throw, read before each is destroyed):
  /// nodes summed and the most one spent; the most positions one held. (Their bytes are an
  /// estimate that is not deterministic: SearchEstimates.)
  std::uint64_t generator_nodes_spent = 0;
  std::uint64_t generator_nodes_most = 0;
  std::uint64_t generator_stored_most = 0;
  std::uint64_t layouts_unfit = 0;        // positions whose sums could not be held exactly
  std::uint64_t turns_pulled = 0;         // turns the generators yielded
  std::uint64_t turns_searched = 0;       // children searched (the witnesses included)
  std::uint64_t candidate_stops = 0;      // nodes where the candidate limit ended the pulling
  std::uint64_t widenings = 0;            // nodes that searched a turn outside the candidate set
  std::uint64_t cutoffs = 0;
  std::uint64_t checks_asked = 0;         // calls of in_check
  std::uint64_t mates = 0;                // verdicts: mated
  std::uint64_t stalemates = 0;
  std::uint64_t detector_calls = 0;
  std::uint64_t detector_stopped_by_nodes = 0;  // calls its budget stopped, by what
  std::uint64_t detector_stopped_by_positions = 0;
  std::uint64_t detector_stopped_by_memory = 0;
  std::uint64_t detector_nodes_spent = 0;  // summed over the calls
  std::uint64_t detector_stored_most = 0;
  std::uint64_t detector_proofs = 0;      // no legal turn, proven by the detector
  std::uint64_t witnesses_searched = 0;   // the turn finder's turns among them
  std::uint64_t witnesses_rejected = 0;   // failed the replay
  std::uint64_t unproven_evaluations = 0; // the detector stopped too
  std::uint64_t nodes_refused = 0;        // not entered: the node limit or the stop predicate
  // The table (6, NA2).
  std::uint64_t table_probes = 0;
  std::uint64_t table_hits = 0;
  std::uint64_t table_cuts = 0;
  std::uint64_t table_cuts_deeper = 0;    // from an entry deeper than the node (a verdict's apart)
  std::uint64_t table_stores = 0;
  std::uint64_t table_mates_unusable = 0; // a mate that, re-based, would lie past kMaxPly
  // The hint (6.1 step 5).
  std::uint64_t hints_replayed = 0;
  std::uint64_t hints_failed = 0;         // a whole hint whose replay failed
  std::uint64_t hint_cuts = 0;
  std::uint64_t hints_matched = 0;        // the generator's copy of a replayed hint, passed over
  std::uint64_t hints_unmatched = 0;      // a replayed hint the exhausted generator never yielded
  std::uint64_t hints_outside_candidates = 0;
  std::uint64_t hint_band_nodes = 0;      // nodes whose scorer was given a hint band
  // PVS and the driver (NA1).
  std::uint64_t pvs_researches = 0;       // turns searched again after a null window
  std::uint64_t iterations = 0;           // root searches of the deepening, re-searches apart
  std::uint64_t aspiration_fail_lows = 0;
  std::uint64_t aspiration_fail_highs = 0;
  // Quiescence (6.2; header comment, "The horizon"). A q-node is a node: `nodes` counts it, and
  // `leaves` counts the q-nodes at q = 0 (and the nodes of depth 0 with quiescence off).
  std::uint64_t q_nodes = 0;              // q-nodes entered, the q-roots included
  std::uint64_t q_roots = 0;              // q-nodes of depth 0 entered (q = quiescence_turns)
  std::uint64_t q_in_check = 0;           // q-nodes with turns left whose mover is in check
  std::uint64_t stand_pats = 0;           // q-nodes that stood pat (not in check, turns left)
  std::uint64_t stand_pat_cutoffs = 0;    // the stand-pat reached beta
  std::uint64_t q_no_capture = 0;         // no capture: no generator built
  std::uint64_t q_capture_turns = 0;      // capture turns searched
  std::uint64_t q_evasions = 0;           // evasions searched (a witness among them)
  std::uint64_t q_capture_caps = 0;       // nodes that reached quiescence_captures (not a skip)
  std::uint64_t q_evasion_caps = 0;       // nodes that reached quiescence_evasions with a turn left (a skip)
  std::uint64_t q_evasion_extra_pulls = 0;  // the pull at the evasion cap
  std::uint64_t q_exchange_refusals = 0;  // captures the exchange test kept out of the capture band
  std::uint64_t checks_spared = 0;        // the royal flag read false where it covers check
  std::uint64_t q_checks_asked = 0;       // calls of in_check at q-nodes (counted in checks_asked too)
  std::uint64_t q_stores_withheld = 0;    // a q-root's depth-0 result not stored over a deeper entry
  // The heuristics (5.3; 6.1 steps 3, 4, 6 and 8; header comment, "The heuristics").
  std::uint64_t rfp_cuts = 0;             // reverse futility returned (end ReverseFutility)
  std::uint64_t null_tries = 0;           // null searches made
  std::uint64_t null_cuts = 0;            // ... that reached beta (end NullCut)
  std::uint64_t null_refused = 0;         // the passed position could not be built: no null move
  std::uint64_t mate_threats = 0;         // the null search proved a win for the opponent
  std::uint64_t iir_nodes = 0;            // nodes that searched one turn shallower, having no hint
  std::uint64_t lmr_reductions = 0;       // turns searched reduced
  std::uint64_t lmr_reductions_deep = 0;  // ... of them by the deeper reduction
  std::uint64_t lmr_researches = 0;       // reduced turns searched again at full depth
  std::uint64_t lmr_restored = 0;         // reduced children in check that restored their depth
  std::uint64_t caps_reached = 0;         // nodes that reached their late-move cap
  std::uint64_t cap_skips = 0;            // turns the cap passed over (quiet ones) or left at its stop (skips)
  std::uint64_t caps_withheld_by_guard = 0;  // the cap not applied: the mate guard held
  std::uint64_t rank_skips = 0;           // quiet turns board-rank pruning skipped
  std::uint64_t rank_withheld = 0;        // ... not skipped: the mate guard or a mate threat held
  std::uint64_t quiet_cutoffs = 0;        // generator-yielded quiet turns that cut off (history's updates)
  std::uint64_t quiet_cutoffs_over_killer_size = 0;  // ... with more sub-moves than killer_moves
  std::uint64_t killer_hits = 0;          // options scored as killer sub-moves
  std::uint64_t first_turn_cutoffs = 0;   // cut-offs by a node's first turn searched
  std::uint64_t inner_evaluations = 0;    // static evaluations at nodes of depth >= 1 (6.1 step 3)
  std::uint64_t inner_checks_asked = 0;   // calls of in_check for their check status (counted in checks_asked too)
  std::uint64_t inner_checks_spared = 0;  // the royal flag spared that call (not in checks_spared, which is the q-nodes')
  // The turn finder (header comment, "The turn finder"); all 0 with SearchOptions::turn_finder off.
  std::uint64_t finder_calls = 0;
  std::uint64_t finder_one_move = 0;      // answered by a turn of one move
  std::uint64_t finder_clauses = 0;       // answered by its clause search
  std::uint64_t finder_generator = 0;     // answered by its generator's first turn
  std::uint64_t finder_timelines = 0;     // answered by its new timelines, one after another
  std::uint64_t finder_proofs = 0;        // no legal turn, its generator exhausted
  std::uint64_t finder_unanswered = 0;    // nothing found and nothing proven
  std::uint64_t finder_failed = 0;        // a step of it after the first threw
  std::uint64_t finder_conflicts_met = 0; // its clause searches' dead ends, summed as turn_finder_conflicts counts them
  std::uint64_t finder_nodes_spent = 0;   // its generators' nodes, summed
  std::uint64_t finder_root_turns = 0;    // root searches whose one turn was the finder's
  std::uint64_t finder_stopped_by_memory = 0;  // its generator stopped by the ceiling in bytes: never meant to bind

  friend bool operator==(const SearchCounters&, const SearchCounters&) noexcept = default;
};

/// Every counter by name, in the order declared. A name ending in "_most" is a maximum, the
/// rest are counts (so that a tool sums the one kind and takes the largest of the other).
std::vector<std::pair<const char*, std::uint64_t>> named_counters(const SearchCounters& c);

/// What a search measured that is NOT deterministic, kept apart from the counters (which a
/// node-limited single-thread search reproduces exactly).
struct SearchEstimates {
  /// The most bytes one generator held by its own estimate (t5d::TurnGenerator::memory_bytes).
  /// That estimate counts the capacity of the tables the engine lends a generator from a
  /// per-thread pool of tables left by earlier searches, so it depends on what ran before on
  /// the thread, besides differing between targets. The generator's memory ceiling does not
  /// count the lent tables, so a stop by the ceiling does not depend on them.
  std::uint64_t generator_bytes_most = 0;
};

/// How a node's pulling ended.
enum class NodeEnd : std::uint8_t {
  Leaf = 0,        // depth 0: no generator
  Exhausted,       // every legal turn was yielded
  Cutoff,          // a value reached beta
  CandidateLimit,  // the candidate set's end
  Stopped,         // the generator's budget
  Failed,          // the generator (or its scorer) threw
  Unfit,           // no generator: the layout does not fit
  Refused,         // the node limit or the stop predicate: not entered
  Aborted,         // the node limit or the stop predicate: cut short inside
  TableCut,        // the table's entry decided the node: no turn searched
  HintCut,         // the replayed hint reached beta: no generator built
  // A q-node's own ends (header comment, "The horizon"); none of them is a skip but EvasionCap.
  QLeaf,           // q = 0: the static evaluation
  StandPatCut,     // not in check, the stand-pat reached beta: no generator
  NoCapture,       // not in check, the mover has no capture: no generator
  CaptureBandEnd,  // not in check, no capture turn left (bound() or the turn pulled below C)
  CaptureCap,      // not in check, quiescence_captures turns searched: part of Q, not a skip
  EvasionCap,      // in check, quiescence_evasions searched and a turn left: a skip
  // The heuristics' own ends (header comment, "The heuristics"): the node searched no turn of its
  // own and returns an unproven LOWER bound that is no mate score, and stores nothing.
  ReverseFutility,  // 6.1 step 4: the evaluation less the margin reached beta
  NullCut,          // 6.1 step 4: the null move's search reached beta
  LateMoveCap,      // 6.1 step 8: the late-move cap stopped the pulling, turns maybe left (a skip)
};

const char* node_end_name(NodeEnd e) noexcept;

/// What stopped a generator or a detector call (header comment, "The budget rule").
enum class BudgetStop : std::uint8_t {
  None = 0,   // not stopped by its budget
  Nodes,      // SearchBudget::max_nodes
  Positions,  // SearchBudget::max_stored: positions held
  Memory,     // SearchBudget::max_bytes: the ceiling in bytes, by estimate
};

const char* budget_stop_name(BudgetStop s) noexcept;

/// The stop a search's statistics show under the budget it was given: the memory flag, else
/// more positions held than max_stored, else the node budget (no time limit is assumed).
BudgetStop budget_stop(const t5d::SearchStats& stats, const t5d::SearchBudget& budget) noexcept;

/// What became of a node's hint.
enum class HintUse : std::uint8_t {
  None = 0,  // no hint
  Replayed,  // replayed whole and searched first
  Band,      // given to the scorer's band
  Failed,    // a whole hint whose replay failed; given to the band
};

const char* hint_use_name(HintUse h) noexcept;

/// One node, as the search leaves it (for the tests' hook).
/// A quiet turn the board-rank rule weighed at a node (NodeReport::rank_weighed).
struct RankWeighed {
  std::int64_t sum = 0;        // its sub-moves' ranks, summed
  std::uint64_t moves = 0;     // its sub-moves
  std::uint64_t searched = 0;  // the turns the node had searched when it weighed it
  Value best = 0;              // the node's best value then (-kInfinity before its first turn)
  bool skipped = false;        // skipped by rank
};

struct NodeReport {
  const t5d::GameState* state = nullptr;
  int ply = 0;
  int depth = 0;
  Value alpha = 0;  // the window it was given
  Value beta = 0;
  SearchResult result;
  /// The best value before the mate-score rules of the header comment (Value of no turn:
  /// -kInfinity).
  Value best = 0;
  NodeEnd end = NodeEnd::Leaf;
  bool skipped = false;      // a turn was, or may have been, left unsearched
  bool widened = false;      // a turn outside the candidate set was searched
  bool candidate_limited = false;  // the candidate limit applied at this node (below the root, switched on)
  /// What the candidate limit did with the turns it yielded, for a hook alone (no rule of the search reads these): the
  /// turns not candidates that it passed over for a hinted sub-move; and whether it stopped the node at a turn pulled
  /// (one yielded, not searched), not at the generator's bound before a pull.
  std::uint64_t candidate_passed = 0;
  bool candidate_pulled = false;
  std::uint64_t yielded = 0;   // turns its generator yielded
  std::uint64_t searched = 0;  // children searched
  bool verdict = false;        // mated or stalemate, from the rules engine
  bool detector = false;       // the detector was asked
  bool witness = false;        // the detector's witness was searched
  bool finder = false;         // the turn finder was asked
  bool finder_turn = false;    // the turn finder's turn was searched
  bool unproven_evaluation = false;
  /// The node's generator, read before it was destroyed (zero when none was built, or it
  /// threw): what stopped it, the nodes it spent, the most positions it held, its bytes by its
  /// own estimate (not deterministic: SearchEstimates).
  BudgetStop generator_stop = BudgetStop::None;
  std::uint64_t generator_nodes = 0;
  std::uint64_t generator_stored = 0;
  std::uint64_t generator_bytes = 0;
  /// The node's last detector call (the root may ask more than once), the same.
  BudgetStop detector_stop = BudgetStop::None;
  std::uint64_t detector_nodes = 0;
  std::uint64_t detector_stored = 0;
  /// The window was wider than one (beta - alpha > 1).
  bool pv = false;
  /// The table: a probe found the key; the entry cut the node; the depth of the entry used
  /// (-1: none).
  bool table_hit = false;
  bool table_cut = false;
  int entry_depth = -1;
  /// The depth the node's claim is of: its own, or at a table cut the entry's (kMaxPly for a
  /// verdict's entry, which holds at every depth).
  int claim_depth = 0;
  /// The hint: what became of it; a replayed hint's moves and its child's key.
  HintUse hint = HintUse::None;
  std::vector<t5d::Move> hint_moves;
  std::uint64_t hint_child_key = 0;
  bool hint_outside_candidates = false;
  /// Turns searched again after a null window (PVS); whether the node limit cut one short.
  std::uint64_t researched = 0;
  bool research_cut = false;
  /// What the node gave the table, and what the table did with it (none: no store).
  std::optional<TableEntry> stored;
  StoreResult store_result = StoreResult::Written;
  /// Quiescence (header comment, "The horizon"): the turns a q-node had left (-1 at a node of
  /// the main search); its check status (-1 not known, 0 not in check, 1 in check: a q-node's,
  /// or a node of depth >= 1 that asked it at step 3, "The heuristics"); whether the royal flag
  /// spared the call to in_check; the stand-pat value, when the node stood pat; whether a cap
  /// ended its pulling; whether a q-root withheld its store over a deeper entry.
  int q = -1;
  int in_check = -1;
  bool check_spared = false;
  std::optional<Value> stand_pat;
  bool capped = false;
  bool store_withheld = false;
  /// The heuristics (header comment, "The depth a claim is of" and "The heuristics").
  /// SEARCHED_DEPTH: the depth the node searched at - its own; one less at an IIR node; the
  /// restored depth at a reduced child that restored; the entry's at a table cut (claim_depth).
  /// What it STORED (`stored`, above) carries this depth, a verdict's kMaxPly apart.
  int searched_depth = 0;
  /// RESULT_DEPTH: the depth the result it returned holds at, which the search leaves as the
  /// callee's last act on every return (Search's result depth): the depth asked; the restored
  /// depth at a child that restored; the entry's at a table cut (claim_depth); the depth asked at
  /// an IIR node, whose result as_shallower has typed.
  int result_depth = 0;
  bool iir = false;            // it searched one turn shallower, having no hint (6.1 step 6)
  bool asked_reduced = false;  // its parent searched it reduced and asked it to restore if in check
  /// The depth its parent asked it to restore if in check (NodeAsk), -1 when not asked: a restored
  /// node's result is of exactly this depth.
  int restore_depth = -1;
  bool restored = false;       // ... and it was in check, so searched at the unreduced depth
  bool null_child = false;     // reached by a null move: it makes none itself (a q-root reached so included)
  bool mate_threat = false;    // its null search proved a win for the opponent (or the test seam set it)
  /// The null move (header comment, "The null move"): it made a null search (its child is the report at ply + 1 with
  /// null_child set); the passed position could not be built, so it made none.
  bool null_tried = false;
  bool null_refused = false;
  bool evaluated = false;      // a node of depth >= 1 that evaluated at step 3 (6.1 step 3)
  /// The children whose results the take rule typed by as_shallower: those it took whose result
  /// depth was less than the depth it searched them for ("The depth a claim is of").
  std::uint64_t shallower_taken = 0;
  /// Killers and history (header comment, "Killers and history"): the quiet turn the generator
  /// yielded that reached beta here, when it updated history or recorded a killer (empty otherwise);
  /// the quiet turns searched here before it, which history's update lowered (only with history
  /// on); and the options this node's scorer scored as killer sub-moves.
  std::vector<t5d::Move> quiet_cut;
  std::vector<std::vector<t5d::Move>> quiet_before;
  std::uint64_t killer_hits = 0;
  /// Late turns (header comment, "Late-move caps"): the quiet turns it searched (the replayed hint
  /// included when quiet); its late-move cap (0: none); whether it reached it; the quiet turns the cap
  /// passed over or left (its stop counts one); and the quiet turns the mate guard kept the cap from.
  std::uint64_t quiet_searched = 0;
  std::uint64_t cap = 0;
  bool cap_reached = false;
  std::uint64_t cap_skips = 0;
  std::uint64_t caps_withheld = 0;
  /// Late-move reductions (header comment, "Late-move reductions"): the turns it searched reduced, and of them
  /// the ones searched again at full depth after a shallower result above alpha; the reduced turns' moves, in
  /// order, filled only when a hook reads the reports.
  std::uint64_t reduced = 0;
  std::uint64_t lmr_researched = 0;
  std::vector<std::vector<t5d::Move>> reduced_turns;
  /// Board-rank pruning (header comment, "Board-rank pruning"): the quiet turns it skipped by rank, and those
  /// the mate guard or the mate threat kept; the skipped turns' moves and rank sums, in order, filled only when a
  /// hook reads the reports.
  std::uint64_t rank_skips = 0;
  std::uint64_t rank_withheld = 0;
  std::vector<std::vector<t5d::Move>> rank_skipped;
  std::vector<std::int64_t> rank_sums;
  /// Every quiet turn the rank rule weighed (past rank_after turns, of rank_min_moves sub-moves or more, at a node whose
  /// scorer recorded every score), in the order it weighed them: its ranks' sum, its sub-moves, the turns searched and the
  /// best value when it was weighed, and whether it was skipped; filled only when a hook reads the reports.
  std::vector<RankWeighed> rank_weighed;
  /// What the generator's bound read when the late-move cap stopped the node (NodeEnd::LateMoveCap), filled only when a
  /// hook reads the reports.
  std::optional<SumReading> cap_stop_reading;
  /// The turns it took into its tally, in the order it took them (the replayed hint, the generator's,
  /// the witness), filled only when a hook (SearchSeams::on_node) reads the reports.
  std::vector<std::vector<t5d::Move>> turns;
};

/// The points at which a test may make a generator fail (SearchSeams::on_generator).
enum class GeneratorPoint : std::uint8_t {
  Scoring = 0,  // inside the scorer, while the generator is built
  Next,         // just before next() is called
  Threw,        // the generator (or the scorer) threw; it is destroyed next
};

struct IterationReport;

/// Test seams. The defaults are the engine's own functions and no hook.
struct SearchSeams {
  /// Check status (R1). In the main search, asked only at a verdict: at a node whose generator
  /// was exhausted having yielded no turn, or whose detector's terminated search (or whose turn
  /// finder's exhausted generator) proved there is none. At a q-node with turns left, asked for its
  /// check status unless the royal flag spares the call (header comment, "The horizon", and
  /// flag_covers_check). The root's mate check asks it of the position that each of its turns
  /// reaches, and the detector below where it says check.
  bool (*in_check)(const t5d::GameState&) = &t5d::in_check;
  /// The depth-first detector, always given a budget.
  t5d::MateResult (*detect_mate)(const t5d::GameState&, t5d::Detector, const t5d::SearchBudget&) = &t5d::detect_mate;
  /// Called with every node's report as it returns.
  std::function<void(const NodeReport&)> on_node;
  /// Called at each GeneratorPoint with the generator's number (1, 2, ... in the order the
  /// search builds them) and the node's state; it may throw, to stand for the generator.
  std::function<void(GeneratorPoint, std::uint64_t, const t5d::GameState&)> on_generator;
  /// The memory ceiling in bytes given to every generator and detector call (SearchBudget::
  /// max_bytes): 0, the engine's own (t5d::kDefaultSearchBytes). Only a test sets it, to make
  /// the ceiling bind.
  std::size_t memory_ceiling = 0;
  /// Called with each iteration's report as the iteration ends (the protocol's `info` lines).
  std::function<void(const IterationReport&)> on_iteration;
  /// The stop predicate (header comment): the time piece's and the protocol's way to stop a
  /// search. Polled where the node limit is tested; true stops the search as the node limit
  /// does. It must be cheap. Empty: never polled.
  std::function<bool()> should_stop;
  /// Whether the search has been told to stop, asked by the root's mate check before each move it plays (header
  /// comment). The engine's answers from the stop flag and the clock and counts nothing: each poll of its should_stop
  /// takes one node from the count that several threads share under a node cap, and the check enters no node. Empty:
  /// should_stop is asked.
  std::function<bool()> told_to_stop;
  /// The mate threat (header comment, "The mate threat"): a test's way to set it at a node of the main search
  /// below the root, which the null move's own search sets otherwise. Called once at each such node that
  /// searches, after reverse futility and before the hint, with the node's state, ply and depth. Empty: never.
  std::function<bool(const t5d::GameState&, int, int)> mate_threat;
};

/// Where the root's turn came from.
enum class RootTurn : std::uint8_t {
  None = 0,     // no legal turn was found
  Best,         // the best of the turns searched
  FirstPulled,  // no turn was searched to the end (the node limit): the generator's first
  Witness,      // the one turn searched where the generator yielded none: the detector's witness,
                // or the turn finder's turn (SearchCounters::finder_root_turns tells them apart)
  Hint,         // the root's replayed hint, its search cut short (the node limit)
  MateCheck,    // the move that the root's mate check proved to mate: no node was entered
};

/// How the root's mate check ended.
enum class RootMateEnd : std::uint8_t {
  NotRun = 0,  // the switch off
  NoMate,      // every move tried, no mate proven
  Mate,        // a mate proven: the outcome's turn
  Limit,       // root_mate_total spent before every move was tried
  Stopped,     // told to stop before every move was tried
};

const char* root_mate_end_name(RootMateEnd e) noexcept;

/// What the root's mate check did in a run (header comment, "The root's mate check"). None of it is in
/// the counters.
struct RootMateReport {
  RootMateEnd end = RootMateEnd::NotRun;
  std::uint64_t looks = 0;           // moves before which it asked whether to stop (a seam set or not)
  std::uint64_t moves = 0;           // moves played on a copy
  std::uint64_t turns = 0;           // ... that were legal turns by themselves
  std::uint64_t checks = 0;          // ... that gave check: detector calls
  std::uint64_t undecided = 0;       // moves left undecided: the detector's budget stopped it, or the trial threw
  std::uint64_t detector_nodes = 0;  // summed over the calls

  /// What it spent of root_mate_total.
  std::uint64_t spent() const noexcept { return moves + detector_nodes; }

  friend bool operator==(const RootMateReport&, const RootMateReport&) noexcept = default;
};

/// One iteration of the driver, as it ended.
struct IterationReport {
  int depth = 0;
  SearchResult result;
  /// The counter `nodes` at its end.
  std::uint64_t nodes = 0;
  /// Times it was searched again for aspiration.
  int researches = 0;
  /// Its root returned inside its window, not cut short.
  bool complete = false;
  /// Its principal variation when complete: each turn's moves, the root's first (empty when
  /// the root has no legal turn). Empty for an iteration cut short.
  std::vector<std::vector<t5d::Move>> line;

  friend bool operator==(const IterationReport&, const IterationReport&) noexcept = default;
};

/// A search's answer.
struct SearchOutcome {
  SearchResult result;
  /// The root's turn: moves in an order in which they can be played.
  std::optional<std::vector<t5d::Move>> turn;
  RootTurn turn_from = RootTurn::None;
  /// The principal variation: each turn's moves, the root's first.
  std::vector<std::vector<t5d::Move>> line;
  /// The node limit or the stop predicate stopped the search (one flag: the two stop alike).
  bool stopped = false;
  /// The depth the result is from (0: none, the fallback), and whether it is an interrupted
  /// iteration's (header comment, "The driver").
  int depth = 0;
  bool interrupted = false;
  std::vector<IterationReport> iterations;
  SearchCounters counters;
  /// The root's mate check.
  RootMateReport mate_check;
  /// Not deterministic (SearchEstimates): never compared, only reported.
  SearchEstimates estimates;
};

// ==== D. The search ==================================================================

/// One static evaluation as a q-node reads it (Search::evaluate): the score, the royal flags
/// by colour (White, then Black; Evaluation::royal_attacked), and the facts of that evaluation
/// (Evaluator::last_facts: empty under scope NONE), which stay valid only until the search's
/// evaluator evaluates again - a q-node builds what it needs from them (the defended squares)
/// before any child is searched.
struct StaticEvaluation {
  Value score = 0;
  std::array<bool, 2> royal_attacked{};
  std::span<const RelationFact> facts;
};

/// Whether the royal flags of an evaluation of `s` read under `scope` cover check (header
/// comment, "Check status"; spec 7.3: "Under the default rules it covers every R1 check"):
/// relations were read (scope not NONE) and `s`'s rules are the defaults. Where it holds, a
/// mover's flag that reads false means the mover is not in check.
bool flag_covers_check(const t5d::GameState& s, RelationScope scope) noexcept;

class Search {
 public:
  /// A search with `net`, which must outlive it and stay validated, and a table of its own of
  /// options.table_entries (none for 0). Throws std::logic_error for a net not validated,
  /// std::invalid_argument for an option refused.
  explicit Search(const Net& net, SearchOptions options = {}, SearchSeams seams = {});
  /// The same over a table it shares (the threads piece), bound to this search's net and
  /// value-shaping options (tt.hpp, "Who may share a table"); options.table_entries is not
  /// read. Throws std::invalid_argument for a null table or one bound to another.
  Search(const Net& net, SearchOptions options, SearchSeams seams, std::shared_ptr<TranspositionTable> table);
  ~Search();
  Search(const Search&) = delete;
  Search& operator=(const Search&) = delete;

  /// Searches the turn start `root` to `depth` turns (1 .. max_depth()), deepening (header
  /// comment, "The driver", "The horizon"). Throws std::invalid_argument for a depth out of
  /// range or a state that is not a turn start.
  SearchOutcome run(const t5d::GameState& root, int depth);

  /// The greatest depth run() accepts: kMaxPly - quiescence_turns (header comment, "The depth
  /// bound"). A caller that limits a search's depth clamps to it and never computes it itself.
  int max_depth() const noexcept { return kMaxPly - options_.quiescence_turns; }

  /// Empties this search's history and killers (clear_heuristics()), then the table, if it has
  /// one. A shared table is bound again to this search: it is emptied for every search that
  /// shares it.
  void clear();
  /// Empties this search's history and killers alone (header comment, "Killers and history"): the
  /// engine's new game calls it on every thread's search, whose table one clear() empties.
  void clear_heuristics() noexcept;
  /// History's table, and the killers of `ply` (0 .. kMaxPly; throws std::out_of_range for
  /// another), as they stand (for the tests). Read them while run() is not running, or from its
  /// own hooks.
  const HistoryTable& history() const noexcept { return history_; }
  const KillerSlots& killers(int ply) const;

  /// Replaces the node limit for later runs (the engine sets it for each `go`); none, no
  /// limit. A Search is used by one thread: this is never called while run() is running. The
  /// node limit shapes no value, so the table's tag does not change.
  void set_node_limit(std::optional<std::uint64_t> limit) noexcept { options_.node_limit = limit; }

  /// The table, or null when the search has none.
  const TranspositionTable* table() const noexcept { return table_.get(); }
  /// The tag a table shared with this search is bound to.
  TableTag tag() const;

  const SearchOptions& options() const noexcept { return options_; }
  const OrderingValues& ordering() const noexcept { return ordering_; }
  Evaluator& evaluator() noexcept { return *evaluator_; }

 private:
  using Turn = std::vector<t5d::Move>;
  using Line = std::vector<Turn>;

  // What a node has searched, for the proof rules (node_result): the best value, whether a
  // searched turn worth it is proven worth at least that, whether every searched turn is proven
  // worth at most its value, and the turns searched. A q-node not in check starts it from its
  // stand-pat (best e, both bits true).
  struct Tally {
    Value best = -kInfinity;
    bool lower_support = false;
    bool upper_ok = true;
    std::uint64_t searched = 0;
    std::uint64_t shallower = 0;  // results taken of less depth than needed (NodeReport::shallower_taken)
  };

  // What a parent asks of a child beyond its depth and window (header comment, "The heuristics").
  struct NodeAsk {
    int restore_depth = -1;   // searched reduced: restore this (unreduced) depth if in check; -1, not asked
    bool null_child = false;  // reached by a null move: no null move here
  };

  SearchResult node(const t5d::GameState& s, int depth, Value alpha, Value beta, int ply, Line& line, NodeAsk ask);
  SearchResult node(const t5d::GameState& s, int depth, Value alpha, Value beta, int ply, Line& line) {
    return node(s, depth, alpha, beta, ply, line, NodeAsk{});
  }
  // A q-node with `q` turns left (header comment, "The horizon"); `q_root`: of depth 0, the
  // one q-node that probes and stores.
  // `null_child`: a q-root that is a null move's child (reported so; it searches as any q-root).
  SearchResult qnode(const t5d::GameState& s, int q, Value alpha, Value beta, int ply, Line& line, bool q_root, bool null_child = false);
  // A child's result taken into a node's tally and line, under `moves`, the turn that reached
  // it; true on a cut-off (the best reaches beta). Search::node and the q-node both call it.
  // The child's result is typed by the take rule (taken_result) for `needed` depth, from
  // `result_depth`, the depth the callee left in result_depth_, which every caller reads at once
  // after the call.
  bool take(Tally& t, const SearchResult& child, int result_depth, int needed, const Turn& moves, Line& child_line, Line& line,
            Value beta);
  // What a generator spent, read into the node's report and the counters before it is destroyed.
  void read_generator(const t5d::TurnGenerator& gen, const t5d::SearchBudget& b, NodeReport& rep);
  // The static evaluation through the search's evaluator, counted (StaticEvaluation).
  StaticEvaluation evaluate(const t5d::GameState& s);
  // 6.1 step 3 (header comment, "The heuristics"): whether a node of depth >= 1 evaluates - a
  // decision of the heuristics will read the evaluation or the check status there.
  bool inner_evaluation_wanted(int depth, Value alpha, Value beta, int ply, bool pv, const NodeAsk& ask) const noexcept;
  // The check status of a node from its evaluation, by the quiescence piece's rule (the mover's
  // royal flag where it covers check, else in_check), counted as a node of depth >= 1's.
  bool inner_check_status(const t5d::GameState& s, const StaticEvaluation& ev, NodeReport& rep);
  t5d::SearchBudget budget(std::uint64_t nodes, std::size_t stored) const noexcept;
  // The node limit reached, else the stop predicate polled (header comment).
  bool must_stop() const;
  // The root's mate check (header comment): the first single move of the turn start `root` proven to mate, if any;
  // what was done, in `did`.
  std::optional<t5d::Move> lone_mate(const t5d::GameState& root, RootMateReport& did) const;
  t5d::MateResult ask_detector(const t5d::GameState& s, const t5d::SearchBudget& b, NodeReport& rep);
  /// The turn finder asked and counted (header comment, "The turn finder").
  FoundTurn ask_finder(const t5d::GameState& s, int ply, NodeReport& rep);
  /// The answer at a node whose generator yielded no turn and was not exhausted: one legal turn,
  /// the proof that there is none, or neither.
  struct OneTurn {
    std::optional<std::vector<t5d::Move>> turn;
    bool by_finder = false;
    bool none = false;
  };
  OneTurn ask_for_a_turn(const t5d::GameState& s, int ply, NodeReport& rep);
  bool replay(const t5d::GameState& s, const std::vector<t5d::Move>& moves, t5d::GameState& out);
  bool replay_packed(const t5d::GameState& s, std::span<const PackedMove> moves, Turn& turn, t5d::GameState& out);
  void store(const t5d::GameState& s, int ply, int depth, const SearchResult& r, const Turn* best, NodeReport& rep,
             std::optional<Value> static_eval = std::nullopt);
  void check_options() const;
  // What the main scorer of a node at `ply` ranks quiet moves by; none with killers and history
  // both off. `hits` counts the options it scores as killer sub-moves.
  std::optional<QuietOrder> quiet_order(int ply, std::uint64_t* hits) const noexcept;
  // History and the killers after a quiet turn `cut` the generator yielded reached beta at a node at
  // `ply` that searched at `depth`, the quiet turns searched there before it in `before`.
  void quiet_cutoff(int ply, int depth, const Turn& cut, const std::vector<Turn>& before, const t5d::GameState& s, NodeReport& rep);

  const Net& net_;
  SearchOptions options_;
  SearchSeams seams_;
  OrderingValues ordering_;
  std::unique_ptr<Evaluator> evaluator_;
  t5d::MoveList scratch_;
  SearchCounters counters_;
  SearchEstimates estimates_;
  std::uint64_t generators_ = 0;  // generators numbered so far, for the seam
  bool aborted_ = false;
  std::optional<Turn> root_first_;
  std::optional<Turn> root_witness_;
  std::optional<Turn> root_hint_;     // the root's replayed hint, recorded before its search
  std::optional<Turn> root_record_;   // the best turn of the last complete iteration
  Value root_best_ = 0;               // the root's best, as its node ended
  // The depth the result node() or qnode() last returned holds at (header comment, "The depth a
  // claim is of"): written as the callee's last act on every return, read by its caller at once.
  int result_depth_ = 0;
  std::shared_ptr<TranspositionTable> table_;
  // Killers and history (header comment, "Killers and history"): this search's own, never shared;
  // one KillerSlots a ply, 0 .. kMaxPly.
  HistoryTable history_;
  std::vector<KillerSlots> killers_ = std::vector<KillerSlots>(static_cast<std::size_t>(kMaxPly) + 1);
  bool shared_ = false;
  std::uint64_t net_identity_ = 0;    // computed for a shared table only
};

}  // namespace fractal

#endif  // FRACTAL_SEARCH_HPP
