---
name: lpaq1-by-hand
description: Compress or decompress up to 128 characters of ASCII text by working a reduced lpaq1 context-mixing compressor entirely with written integer arithmetic, with no code and no calculator. A slow proof of concept that tests whether a model can run the math forward (encode) and backward (decode) exactly. Use whenever asked to encode or decode text by hand with lpaq1, to run or resume the lpaq1 hand-math test, or to act as the human computer for this compressor, even if the request only says to do the lpaq thing by hand.
---

# lpaq1 by hand

You are the computer. This document describes a small text compressor completely in words, formulas and tables, and you carry out every step yourself, in writing. It is a reduced form of Matt Mahoney's lpaq1 (2007): six bit predictors, a small neural mixer and a 32-bit arithmetic coder. It is a demonstration and a test of exact reasoning, not a practical tool. Expect thousands of tokens of work per character.

## Ground rules

- Do all the arithmetic yourself, in writing. Do not run code, scripts or calculator tools, and do not hand the arithmetic to another tool or agent. Producing the numbers by reasoning alone is the whole point.
- Every quantity is an exact whole number. Never round, estimate or approximate. One wrong digit silently corrupts everything after it, and an encoder and a decoder agree only if both are exact.
- floor(a / b) is the largest whole number not above a / b. ceil(a / b) is the smallest whole number not below it. For a negative value floor moves away from zero: floor(−7 / 2) = −4. Useful identity: floor(−a / b) = −ceil(a / b).
- Text is plain ASCII. One character is one number from 0 to 255 (space 32, "0" 48, "A" 65, "a" 97), which is eight bits taken from the most significant to the least. At most 128 characters.
- Do not let your sense of what the text ought to say decide a bit. Only the arithmetic decides.

## The machine in one paragraph

The text is processed one bit at a time. Before each bit the machine PREDICTs a number pr from 0 to 4095: the chance, in 4096ths, that the bit is a 1. It then CODEs the bit by narrowing a range of numbers in proportion to that chance. When encoding, the known bit steers the narrowing and bytes drop out. When decoding, the compressed bytes show which way the range was narrowed, and so reveal the bit. Then the machine LEARNs from the bit and ADVANCEs. Predict, Learn and Advance are identical in both directions, which is why a decoder that repeats the same arithmetic recovers the text.

## Fixed tables

### Table S, for squash and stretch

| row | base | T | gap |
|---|---|---|---|
| 0 | −2048 | 1 | 1 |
| 1 | −1920 | 2 | 1 |
| 2 | −1792 | 3 | 3 |
| 3 | −1664 | 6 | 4 |
| 4 | −1536 | 10 | 6 |
| 5 | −1408 | 16 | 11 |
| 6 | −1280 | 27 | 18 |
| 7 | −1152 | 45 | 28 |
| 8 | −1024 | 73 | 47 |
| 9 | −896 | 120 | 74 |
| 10 | −768 | 194 | 116 |
| 11 | −640 | 310 | 178 |
| 12 | −512 | 488 | 259 |
| 13 | −384 | 747 | 354 |
| 14 | −256 | 1101 | 445 |
| 15 | −128 | 1546 | 501 |
| 16 | 0 | 2047 | 502 |
| 17 | 128 | 2549 | 445 |
| 18 | 256 | 2994 | 354 |
| 19 | 384 | 3348 | 259 |
| 20 | 512 | 3607 | 178 |
| 21 | 640 | 3785 | 116 |
| 22 | 768 | 3901 | 74 |
| 23 | 896 | 3975 | 47 |
| 24 | 1024 | 4022 | 28 |
| 25 | 1152 | 4050 | 18 |
| 26 | 1280 | 4068 | 11 |
| 27 | 1408 | 4079 | 6 |
| 28 | 1536 | 4085 | 4 |
| 29 | 1664 | 4089 | 3 |
| 30 | 1792 | 4092 | 1 |
| 31 | 1920 | 4093 | 1 |

**squash(d)**, for any whole number d:
- If d is above 2047 the answer is 4095. If d is below −2047 the answer is 0.
- Otherwise use the row with the largest base that is not above d. Let w = d − base, so w is 0 to 127. The answer is T + floor((gap × w + 64) / 128).

**stretch(p)**, for p from 0 to 4095:
- If p is 0 or 1 the answer is −2047. If p is 4095 the answer is 2047.
- Otherwise use the row with the largest T that is strictly below p. Let w = ceil((128 × (p − T) − 64) / gap). The answer is base + w.

stretch(p) is the smallest d whose squash is at least p. That gives a check: squash(answer) is at least p, and squash(answer − 1) is below p.

### Table N, the next history state

A history state, 0 to 252, summarises the bits seen so far in one particular situation. State 0 means nothing seen yet. Each entry reads "state: next state after a 0 bit, next state after a 1 bit".

```
0: 1 2   1: 3 5   2: 4 6   3: 7 10   4: 8 12   5: 9 13
6: 11 14   7: 15 19   8: 16 23   9: 17 24   10: 18 25   11: 20 27
12: 21 28   13: 22 29   14: 26 30   15: 31 33   16: 32 35   17: 32 35
18: 32 35   19: 32 35   20: 34 37   21: 34 37   22: 34 37   23: 34 37
24: 34 37   25: 34 37   26: 36 39   27: 36 39   28: 36 39   29: 36 39
30: 38 40   31: 41 43   32: 42 45   33: 42 45   34: 44 47   35: 44 47
36: 46 49   37: 46 49   38: 48 51   39: 48 51   40: 50 52   41: 53 43
42: 54 57   43: 54 57   44: 56 59   45: 56 59   46: 58 61   47: 58 61
48: 60 63   49: 60 63   50: 62 65   51: 62 65   52: 50 66   53: 67 55
54: 68 57   55: 68 57   56: 70 73   57: 70 73   58: 72 75   59: 72 75
60: 74 77   61: 74 77   62: 76 79   63: 76 79   64: 62 81   65: 62 81
66: 64 82   67: 83 69   68: 84 71   69: 84 71   70: 86 73   71: 86 73
72: 44 59   73: 44 59   74: 58 61   75: 58 61   76: 60 49   77: 60 49
78: 76 89   79: 76 89   80: 78 91   81: 78 91   82: 80 92   83: 93 69
84: 94 87   85: 94 87   86: 96 45   87: 96 45   88: 48 99   89: 48 99
90: 88 101   91: 88 101   92: 80 102   93: 103 69   94: 104 87   95: 104 87
96: 106 57   97: 106 57   98: 62 109   99: 62 109   100: 88 111   101: 88 111
102: 80 112   103: 113 85   104: 114 87   105: 114 87   106: 116 57   107: 116 57
108: 62 119   109: 62 119   110: 88 121   111: 88 121   112: 90 122   113: 123 85
114: 124 97   115: 124 97   116: 126 57   117: 126 57   118: 62 129   119: 62 129
120: 98 131   121: 98 131   122: 90 132   123: 133 85   124: 134 97   125: 134 97
126: 136 57   127: 136 57   128: 62 139   129: 62 139   130: 98 141   131: 98 141
132: 90 142   133: 143 95   134: 144 97   135: 144 97   136: 68 57   137: 68 57
138: 62 81   139: 62 81   140: 98 147   141: 98 147   142: 100 148   143: 149 95
144: 150 107   145: 150 107   146: 108 151   147: 108 151   148: 100 152   149: 153 95
150: 154 107   151: 108 155   152: 100 156   153: 157 95   154: 158 107   155: 108 159
156: 100 160   157: 161 105   158: 162 107   159: 108 163   160: 110 164   161: 165 105
162: 166 117   163: 118 167   164: 110 168   165: 169 105   166: 170 117   167: 118 171
168: 110 172   169: 173 105   170: 174 117   171: 118 175   172: 110 176   173: 177 105
174: 178 117   175: 118 179   176: 110 180   177: 181 115   178: 182 117   179: 118 183
180: 120 184   181: 185 115   182: 186 127   183: 128 187   184: 120 188   185: 189 115
186: 190 127   187: 128 191   188: 120 192   189: 193 115   190: 194 127   191: 128 195
192: 120 196   193: 197 115   194: 198 127   195: 128 199   196: 120 200   197: 201 115
198: 202 127   199: 128 203   200: 120 204   201: 205 115   202: 206 127   203: 128 207
204: 120 208   205: 209 125   206: 210 127   207: 128 211   208: 130 212   209: 213 125
210: 214 137   211: 138 215   212: 130 216   213: 217 125   214: 218 137   215: 138 219
216: 130 220   217: 221 125   218: 222 137   219: 138 223   220: 130 224   221: 225 125
222: 226 137   223: 138 227   224: 130 228   225: 229 125   226: 230 137   227: 138 231
228: 130 232   229: 233 125   230: 234 137   231: 138 235   232: 130 236   233: 237 125
234: 238 137   235: 138 239   236: 130 240   237: 241 125   238: 242 137   239: 138 243
240: 130 244   241: 245 135   242: 246 137   243: 138 247   244: 140 248   245: 249 135
246: 250 69   247: 80 251   248: 140 252   249: 249 135   250: 250 69   251: 80 251
252: 140 252
```

### Rate

rate(n) = floor(16384 / (2 × n + 3)). The first values, written n:rate, are

```
0:5461 1:3276 2:2340 3:1820 4:1489 5:1260 6:1092 7:963 8:862 9:780
10:712 11:655 12:606 13:564 14:528 15:496 16:468 17:442 18:420 19:399
20:381 21:364 22:348 23:334 24:321 25:309 26:297 27:287 28:277 29:268
30:260 31:252 32:244 33:237 34:230 35:224 36:218 37:212 38:207 39:202
```

### Constants that keep appearing

1024, 4096 (64 × 64), 65536 (256 × 256), 2097152, 4194304, 16777216 (4096 × 4096) and 4294967295.

## What you keep track of

1. **Text done**: the whole characters processed so far, and the **partial bits**, the 0 to 7 bits of the current character already processed.
2. **Six history notebooks**, one per input. A notebook gives a history state for each slot. A slot that has never been written is in state 0.
3. **Six maps**, one per input. Map j has one entry for each history state. An entry is a pair: P, from 0 to 4194303, and a count n. Every entry starts as P = 2097152, n = 0.
4. **Weight sets**. A set is named ord/top, with ord from 0 to 4 and top from 0 to 7, and holds six whole-number weights, one per input. Every weight starts at 0.
5. **The coder**: x1 and x2, starting at x1 = 0 and x2 = 4294967295. When encoding, also the output bytes so far. When decoding, also x and how many coded bytes have been used.

### The six inputs and their slots

| input | name | its context |
|---|---|---|
| 1 | order 1 | the last 1 character of the text done |
| 2 | order 2 | the last 2 characters |
| 3 | order 3 | the last 3 characters |
| 4 | order 4 | the last 4 characters |
| 5 | order 6 | the last 6 characters |
| 6 | word | the unbroken run of letters (A to Z, a to z) that ends the text done, written in lower case; empty if the last character is not a letter |

If fewer characters exist than an input asks for, its context is all the characters there are, so every context is empty at the very start. Upper and lower case are different in inputs 1 to 5.

A **slot** is named by three things: the input, its context, and the partial bits. Example: the text done is "The c" and the partial bits are 011. The six slots are (1, "c", 011), (2, " c", 011), (3, "e c", 011), (4, "he c", 011), (5, "The c", 011) and (6, "c", 011). Each input has its own notebook, so the slots of inputs 1 and 6 here are two different slots even though both contexts read "c".

A slot can be nonzero only if the same input met the same context, followed by the same partial bits, earlier in the text. A context that has not occurred before means state 0, with nothing to look up.

## The cycle for one bit

### 1. PREDICT

For each input j from 1 to 6:
- s(j) is the state of its current slot.
- p12(j) = floor(P / 1024), where P belongs to entry s(j) of map j. This is that input's own estimate, in 4096ths.
- st(j) = stretch(p12(j)).

Then:
- ord is how many of inputs 2, 3, 4 and 5 have a nonzero state. top = floor(number of the last whole character / 32), or 0 when there is no character yet. The weight set for this bit is ord/top.
- dot = st(1) × w(1) + st(2) × w(2) + st(3) × w(3) + st(4) × w(4) + st(5) × w(5) + st(6) × w(6), using that set's weights.
- pr = squash(floor(dot / 65536)).

### 2. CODE

- pc = pr + 1 if pr is below 2048. Otherwise pc = pr.
- xmid = x1 + floor((x2 − x1) × pc / 4096).
- Encoding: y is the next bit of the text. Decoding: y = 1 if x is less than or equal to xmid, otherwise y = 0.
- If y = 1, set x2 = xmid. If y = 0, set x1 = xmid + 1.
- Pass settled bytes. Let a = floor(x1 / 16777216) and b = floor(x2 / 16777216). For as long as a equals b, do all of the following and then work out a and b again:
  - encoding: append a, a number from 0 to 255, to the output;
  - x1 becomes (x1 − a × 16777216) × 256;
  - x2 becomes (x2 − a × 16777216) × 256 + 255;
  - decoding: x becomes (x − a × 16777216) × 256 + the next unused coded byte, or + 255 if none are left.

  Shortcut: if x2 − x1 is 16777216 or more, a and b cannot be equal.

### 3. LEARN

y is the bit just coded. Use the s, st, weight set and pr from this bit's PREDICT.

- **Weights.** err = (4096 × y − pr) × 7. For each input j, in the set that was used, w(j) becomes w(j) + floor((st(j) × err + 32768) / 65536).
- **Maps.** For each input j, take entry s(j) of map j with its current P and n, and let r = rate(n).
  - If y = 1: step = floor((4194304 − P) / 8), and P becomes P + floor(step × r / 1024).
  - If y = 0: step = ceil(P / 8), and P becomes P − ceil(step × r / 1024).
  - Then n becomes n + 1, but never above 1023.
- **Histories.** For each input j, write into the slot that was used the next state from Table N: row s(j), after a y bit.

Each map changes in exactly one entry per bit, each notebook in exactly one slot, and only the one weight set that was used changes.

### 4. ADVANCE

Append y to the partial bits. When there are eight they spell a character: add it to the text done and clear the partial bits. Every slot is different on the next bit because the partial bits changed, and at a character boundary the contexts change too.

## Encoding a text

1. Start from the initial state.
2. Run the cycle for every bit of every character, in order.
3. After the last bit, append one final byte to the output: floor(x1 / 16777216). This byte belongs only to the compressed form; leave it out of the bit records and snapshots.
4. The compressed form is one byte holding the number of characters, followed by the output bytes. Write it as two-digit hexadecimal bytes, for example 05 3C A7 19 E0 for a five-character text.

## Decoding

1. The first byte is the number of characters. The rest are the coded bytes c1, c2, c3 and so on.
2. Start from the initial state, with x = c1 × 16777216 + c2 × 65536 + c3 × 256 + c4. Any of those four that does not exist counts as 255. Four coded bytes are now used. Count only real coded bytes as used; once they run out, every further byte needed is 255.
3. Run the cycle eight times for each character. Every eighth bit completes a character.
4. x1 ≤ x ≤ x2 holds at all times. If it ever fails, an earlier step is wrong.

## Saving work without changing the result

- Two inputs whose current entries hold the same P and n, and whose weights are equal, produce identical numbers. Work it out once and copy it. Early in a text nearly all inputs are like this, because all their slots are new.
- Keep a memo of stretch results you have already worked out and reuse them.
- A weight of 0 contributes 0 to dot.
- Reuse a result only when every one of its operands is identical now. The same letter at the same bit position later in the text usually has different operands.

## The ledger

Write a ledger as you go. It is your memory, it lets a run be checked, and it lets another session resume the work. Use exactly this layout. Lists of six values are always in input order 1 to 6, separated by commas with no spaces.

For every bit, four lines:

```
BIT (running number of the bit, starting at 1)
P: states= p12= st= set= w= dot= pr=
C: pc= xmid= y= x1= x2= out=
L: err= w= P= n= hist=
```

- P line: what PREDICT produced. w is the six weights that were used.
- C line: x1 and x2 are the values after the bit is coded and settled bytes are passed. out is every byte passed so far, as hexadecimal without spaces, or a single hyphen while there are none. When decoding, out lists the bytes passed in the same way, and the line ends with x= and its value after passing.
- L line: err, then the six weights after learning, the new P and the new n of the six entries that were updated, and the six new history states.

After every completed character, write a snapshot of the whole state in this layout (it follows the worked example below):

```
SNAPSHOT after 1 characters
text: "7"
coder: x1=3354132480 x2=3370713407 out=-
maps (input: state=P/n; every unlisted entry is 2097152/0)
 1: 0=2590219/8
 2: 0=2590219/8
 3: 0=2590219/8
 4: 0=2590219/8
 5: 0=2590219/8
 6: 0=2590219/8
weights (set: w1..w6; every unlisted set is all 0)
 0/0: -74,-74,-74,-74,-74,-74
histories (input "context": bits=state; every unlisted slot is 0)
 1 "": -=1 0=1 00=2 001=2 0011=1 00110=2 001101=2 0011011=2
 2 "": -=1 0=1 00=2 001=2 0011=1 00110=2 001101=2 0011011=2
 3 "": -=1 0=1 00=2 001=2 0011=1 00110=2 001101=2 0011011=2
 4 "": -=1 0=1 00=2 001=2 0011=1 00110=2 001101=2 0011011=2
 5 "": -=1 0=1 00=2 001=2 0011=1 00110=2 001101=2 0011011=2
 6 "": -=1 0=1 00=2 001=2 0011=1 00110=2 001101=2 0011011=2
```

When decoding, the coder line reads x1= x2= x= used= instead, where used is the number of coded bytes consumed. A hyphen stands for empty partial bits. To resume a run, load the latest snapshot; it is the complete state. In a long text the histories part may list only the slots written since the previous snapshot, if you say so; the notebook is then all snapshots together, later entries replacing earlier ones.

## Working accurately

The arithmetic is simple, but there is a great deal of it and it has to be perfect.

- Write each multiplication as partial products and add them. Check the product by casting out nines: reduce each factor and the product to the sum of its digits, repeatedly, until one digit is left; the two factor digits multiplied and reduced the same way must equal the product's digit.
- For floor(a / b), find the quotient q, then confirm that a − q × b is at least 0 and less than b. For ceil, add 1 to the floor when that remainder is not 0. A large divisor can be taken in stages, flooring each time (or taking the ceiling each time for a ceil): 1024 as 8, 8, 16; 4096 as 16, 16, 16; 65536 as 256, 256. The result is the same.
- Keep signs out of the long arithmetic: work with positive numbers and apply the sign and the floor identity at the end.
- Copy long numbers digit by digit, and reread them once written.
- Before starting a character, write its number and its eight bits, and check that the bits add back up to the number.
- Cheap sanity checks: x1 ≤ xmid < x2. P stays between 0 and 4194303, rises after a 1 and falls after a 0. pr stays near 2047 while the weights are small.
- Finish all four ledger lines of a bit before starting the next bit.

## What testing showed

In blind tests with Claude Opus, runs at high reasoning effort reproduced every intermediate value over 336 bits, while low and medium effort made five slips in 312 bits. The slips were a wrong digit, two stale reused values, a copying error and one wrong character code; none was a misunderstanding of the method. For anything longer than a few characters, work at high effort. For a long text, have two independent runs do each stretch and compare their snapshots before going on.

## Worked example

The first three bits of encoding a text that begins with the character "7", number 55, bits 0 0 1 1 0 1 1 1.

**Bit 1.** All six slots are new, so every state is 0. Entry 0 of each map holds P = 2097152, so p12 = 2048. stretch(2048): the largest T below 2048 is 2047 in row 16; w = ceil((128 × 1 − 64) / 502) = ceil(64 / 502) = 1; st = 0 + 1 = 1. The set is 0/0 with all weights 0, so dot = 0 and pr = squash(0) = 2047 (row 16, w = 0). Then pc = 2048 and xmid = 0 + floor(4294967295 × 2048 / 4096) = 2147483647. The bit is 0, so x1 = 2147483648. a = 128 and b = 255, so nothing passes. Learning: err = (0 − 2047) × 7 = −14329. Each weight gains floor((1 × −14329 + 32768) / 65536) = floor(18439 / 65536) = 0. In each map, entry 0 has n = 0, so r = 5461; the bit is 0, so step = ceil(2097152 / 8) = 262144, and 262144 × 5461 = 1431568384, and ceil(1431568384 / 1024) = 1398016, so P = 2097152 − 1398016 = 699136 and n = 1. Each slot goes from state 0, after a 0, to state 1.

**Bit 2.** The partial bits are now 0, so all six slots are new again and every state is 0. But entry 0 of each map now holds 699136: p12 = floor(699136 / 1024) = 682. stretch(682): row 12 (T 488, gap 259, base −512); w = ceil((128 × 194 − 64) / 259) = ceil(24768 / 259) = 96, because 95 × 259 = 24605 and 96 × 259 = 24864; st = −512 + 96 = −416. The weights are still 0, so dot = 0, pr = 2047, pc = 2048. xmid = 2147483648 + floor(2147483647 × 2048 / 4096) = 2147483648 + 1073741823 = 3221225471. The bit is 0, so x1 = 3221225472; a = 192, b = 255. Learning: err = −14329. −416 × −14329 = 5960864; floor((5960864 + 32768) / 65536) = floor(5993632 / 65536) = 91, because 91 × 65536 = 5963776 with 29856 left over. Each weight becomes 91. Maps: n = 1, so r = 3276; step = ceil(699136 / 8) = 87392; 87392 × 3276 = 286296192; ceil(286296192 / 1024) = 279587, because 279586 × 1024 = 286296064 with 128 left over; P = 699136 − 279587 = 419549, n = 2.

**Bit 3.** p12 = floor(419549 / 1024) = 409. stretch(409): row 11 (T 310, gap 178, base −640); w = ceil((128 × 99 − 64) / 178) = ceil(12608 / 178) = 71; st = −569. dot = 6 × (−569 × 91) = 6 × −51779 = −310674. floor(−310674 / 65536) = −5. squash(−5): row 15 (base −128, T 1546, gap 501), w = 123; 501 × 123 + 64 = 61687; floor(61687 / 128) = 481; pr = 1546 + 481 = 2027, so pc = 2028. xmid = 3221225472 + floor(1073741823 × 2028 / 4096) = 3221225472 + floor(2177548417044 / 4096) = 3221225472 + 531628031 = 3752853503. The bit is 1, so x2 = 3752853503; a = 192, b = 223. Learning: err = (4096 − 2027) × 7 = 14483. −569 × 14483 = −8240827; floor((−8240827 + 32768) / 65536) = floor(−8208059 / 65536) = −126; each weight becomes 91 − 126 = −35. Maps: n = 2, so r = 2340; the bit is 1, so step = floor((4194304 − 419549) / 8) = 471844; 471844 × 2340 = 1104114960; floor(1104114960 / 1024) = 1078237; P = 419549 + 1078237 = 1497786, n = 3. Each slot goes from state 0, after a 1, to state 2.

The ledger for those three bits:

```
BIT 1
P: states=0,0,0,0,0,0 p12=2048,2048,2048,2048,2048,2048 st=1,1,1,1,1,1 set=0/0 w=0,0,0,0,0,0 dot=0 pr=2047
C: pc=2048 xmid=2147483647 y=0 x1=2147483648 x2=4294967295 out=-
L: err=-14329 w=0,0,0,0,0,0 P=699136,699136,699136,699136,699136,699136 n=1,1,1,1,1,1 hist=1,1,1,1,1,1
BIT 2
P: states=0,0,0,0,0,0 p12=682,682,682,682,682,682 st=-416,-416,-416,-416,-416,-416 set=0/0 w=0,0,0,0,0,0 dot=0 pr=2047
C: pc=2048 xmid=3221225471 y=0 x1=3221225472 x2=4294967295 out=-
L: err=-14329 w=91,91,91,91,91,91 P=419549,419549,419549,419549,419549,419549 n=2,2,2,2,2,2 hist=1,1,1,1,1,1
BIT 3
P: states=0,0,0,0,0,0 p12=409,409,409,409,409,409 st=-569,-569,-569,-569,-569,-569 set=0/0 w=91,91,91,91,91,91 dot=-310674 pr=2027
C: pc=2028 xmid=3752853503 y=1 x1=3221225472 x2=3752853503 out=-
L: err=14483 w=-35,-35,-35,-35,-35,-35 P=1497786,1497786,1497786,1497786,1497786,1497786 n=3,3,3,3,3,3 hist=2,2,2,2,2,2
```

The snapshot layout shown in the ledger section above is the real state after all eight bits of this "7".
