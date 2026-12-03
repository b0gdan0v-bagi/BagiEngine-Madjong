# The rating of online players

The rating of an account is an Elo over the pairs of the four seats of a match.

## The formula

`src/Mahjong/Online/Rating.h`; the numbers are the named constants there.

A match is read as the pairs of its seats. A seat is **counted** (it is in pairs) or not, and its rating **moves** (an account) or stays (a computer). For a counted seat `i` that moves, over every other counted seat `j`:

- `S` is 1 when `i` stands above `j`, 0 when below, 0.5 when level. Seats stand by their final points; a seat that deserted stands below every seat that did not, and two deserters are level.
- `E = 1 / (1 + 10^((Rj - Ri) / 400))`.
- `change = round(K * sum(S - E) / 3)`, a half away from zero, and the rating is held between the bounds.

- **All changes of a match come from the ratings before it.**
- **The divisor is the three pairs of a seat, whatever the number that count:** a match with fewer rated opponents says less and moves less. A seat with no counted opponent has no change, and the match is not one of its rated matches.
- **`K` is larger over an account's first rated matches**, so a new account gets near its place soon and an old one is not thrown about by one match. One `K` and one rating serve every rule preset and both match lengths: a lobby shows one number.
- **At equal ratings one place is worth the same** whichever pair of places it is. Four accounts with one `K` give each other exactly what they take, before the rounding.
- **Points beyond the order are not read:** a match won by far is a match won.
