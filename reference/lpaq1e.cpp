/* lpaq1e.cpp - reference coder for "lpaq1 by hand", November 2026.

Derived from lpaq1.cpp, (C) 2007, Matt Mahoney, matmahoney@yahoo.com

    LICENSE

    This program is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License as
    published by the Free Software Foundation; either version 2 of
    the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but
    WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    General Public License for more details at
    Visit <http://www.gnu.org/copyleft/gpl.html>.

To compress:   lpaq1e c input output [trace]   (input is 1 to 128 bytes)
To decompress: lpaq1e d input output [trace]

lpaq1e is lpaq1 cut down until a person, or a language model, can run
it with written integer arithmetic alone.  It exists to be compared
against such a run: the optional 4th argument names a file that
receives one line of JSON per coded bit holding every intermediate
value (see TRACE below).

KEPT EXACTLY AS IN lpaq1: squash(), stretch(), the bit history
State_table, the StateMap update, the Mixer (dot product and training)
and the 32 bit arithmetic coder.

CHANGED:

1. MatchModel is removed.  The mixer has 6 inputs: orders 1, 2, 3, 4,
   6 and the lowercase word, in that order.  With no match length, the
   mixer weight set is chosen by the number of nonzero bit histories
   among orders 2, 3, 4, 6 (0..4) plus 10 times the 3 high bits of the
   last whole byte, so 40 of the 80 sets are reachable.

2. Both APM (SSE) stages are removed.  The mixer output is coded as is.

3. HashTable is removed.  Each order keeps its bit histories in an
   exact map keyed by the literal context: the last n whole bytes (all
   of them if fewer than n exist), or the whole current run of letters
   folded to lower case, followed by the 0 to 7 bits of the current
   byte.  There are no checksums, collisions or replacement, the
   order 6 context is the real last 6 bytes instead of a 30 bit
   rolling hash, and the word context has no 11 letter horizon.

4. Clean start.  lpaq1 codes its first bit with a fixed p = 2048 and
   lets all 6 history pointers share one table byte during the first
   nibble.  Here every bit, including the first, is predicted the same
   way from 6 separate histories, so the first prediction is
   squash(0) = 2047.

5. The header is a single byte holding the text length (1..128).

TRACE.  Each line describes one bit, in the order things happen:

  bit       1, 2, 3...
  states    the 6 bit histories selected for this bit
  p12       the 6 StateMap outputs (0..4095)
  st        the 6 mixer inputs, stretch(p12)
  set       mixer weight set as [order count, high 3 bits of last byte]
  w         the 6 weights used
  dot       sum of st[i]*w[i]
  pr        mixer output, squash(dot>>16)
  pc, xmid  probability used by the coder (pr, or pr+1 if pr<2048)
            and the split point of the range
  y         the bit
  x1, x2    the range after coding y and passing any leading bytes
  out       all bytes passed so far, in hex
  x         (decompression only) the coder's 4 byte input window
  err       mixer error, ((y<<12)-pr)*7
  w_new     the 6 weights after training
  P_new     22 bit probability of the 6 StateMap entries after update
  n_new     their counts after update
  hist_new  the 6 bit histories after seeing y

To compile:
  g++ -O2 -o lpaq1e lpaq1e.cpp
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <map>
#define NDEBUG  // remove for debugging
#include <assert.h>

// 8, 16, 32 bit unsigned types (adjust as appropriate)
typedef unsigned char  U8;
typedef unsigned short U16;
typedef unsigned int   U32;

FILE* tracef=0;  // if not 0, one line of JSON is written here per bit

// Error handler: print message if any, and exit
void quit(const char* message=0) {
  if (message) printf("%s\n", message);
  exit(1);
}

// Create an array p of n elements of type T
template <class T> void alloc(T*&p, int n) {
  p=(T*)calloc(n, sizeof(T));
  if (!p) quit("out of memory");
}

// Write "name":[a[0],...,a[5]] and then end to the trace
void tr(const char* name, const int* a, const char* end=",") {
  fprintf(tracef, "\"%s\":[%d,%d,%d,%d,%d,%d]%s",
    name, a[0], a[1], a[2], a[3], a[4], a[5], end);
}

///////////////////////////// Squash //////////////////////////////

// return p = 1/(1 + exp(-d)), d scaled by 8 bits, p scaled by 12 bits
int squash(int d) {
  static const int t[33]={
    1,2,3,6,10,16,27,45,73,120,194,310,488,747,1101,
    1546,2047,2549,2994,3348,3607,3785,3901,3975,4022,
    4050,4068,4079,4085,4089,4092,4093,4094};
  if (d>2047) return 4095;
  if (d<-2047) return 0;
  int w=d&127;
  d=(d>>7)+16;
  return (t[d]*(128-w)+t[(d+1)]*w+64) >> 7;
}

//////////////////////////// Stretch ///////////////////////////////

// Inverse of squash. stretch(d) returns ln(p/(1-p)), d scaled by 8 bits,
// p by 12 bits.  d has range -2047 to 2047 representing -8 to 8.  
// p has range 0 to 4095 representing 0 to 1.

class Stretch {
  short t[4096];
public:
  Stretch();
  int operator()(int p) const {
    assert(p>=0 && p<4096);
    return t[p];
  }
} stretch;

Stretch::Stretch() {
  int pi=0;
  for (int x=-2047; x<=2047; ++x) {  // invert squash()
    int i=squash(x);
    for (int j=pi; j<=i; ++j)
      t[j]=x;
    pi=i+1;
  }
  t[4095]=2047;
}

///////////////////////// state table ////////////////////////

// State table:
//   nex(state, 0) = next state if bit y is 0, 0 <= state < 256
//   nex(state, 1) = next state if bit y is 1
//
// States represent a bit history within some context.
// State 0 is the starting state (no bits seen).
// States 1-30 represent all possible sequences of 1-4 bits.
// States 31-252 represent a pair of counts, (n0,n1), the number
//   of 0 and 1 bits respectively.  If n0+n1 < 16 then there are
//   two states for each pair, depending on if a 0 or 1 was the last
//   bit seen.
// If n0 and n1 are too large, then there is no state to represent this
// pair, so another state with about the same ratio of n0/n1 is substituted.
// Also, when a bit is observed and the count of the opposite bit is large,
// then part of this count is discarded to favor newer data over old.

static const U8 State_table[256][2]={
{  1,  2},{  3,  5},{  4,  6},{  7, 10},{  8, 12},{  9, 13},{ 11, 14}, // 0
{ 15, 19},{ 16, 23},{ 17, 24},{ 18, 25},{ 20, 27},{ 21, 28},{ 22, 29}, // 7
{ 26, 30},{ 31, 33},{ 32, 35},{ 32, 35},{ 32, 35},{ 32, 35},{ 34, 37}, // 14
{ 34, 37},{ 34, 37},{ 34, 37},{ 34, 37},{ 34, 37},{ 36, 39},{ 36, 39}, // 21
{ 36, 39},{ 36, 39},{ 38, 40},{ 41, 43},{ 42, 45},{ 42, 45},{ 44, 47}, // 28
{ 44, 47},{ 46, 49},{ 46, 49},{ 48, 51},{ 48, 51},{ 50, 52},{ 53, 43}, // 35
{ 54, 57},{ 54, 57},{ 56, 59},{ 56, 59},{ 58, 61},{ 58, 61},{ 60, 63}, // 42
{ 60, 63},{ 62, 65},{ 62, 65},{ 50, 66},{ 67, 55},{ 68, 57},{ 68, 57}, // 49
{ 70, 73},{ 70, 73},{ 72, 75},{ 72, 75},{ 74, 77},{ 74, 77},{ 76, 79}, // 56
{ 76, 79},{ 62, 81},{ 62, 81},{ 64, 82},{ 83, 69},{ 84, 71},{ 84, 71}, // 63
{ 86, 73},{ 86, 73},{ 44, 59},{ 44, 59},{ 58, 61},{ 58, 61},{ 60, 49}, // 70
{ 60, 49},{ 76, 89},{ 76, 89},{ 78, 91},{ 78, 91},{ 80, 92},{ 93, 69}, // 77
{ 94, 87},{ 94, 87},{ 96, 45},{ 96, 45},{ 48, 99},{ 48, 99},{ 88,101}, // 84
{ 88,101},{ 80,102},{103, 69},{104, 87},{104, 87},{106, 57},{106, 57}, // 91
{ 62,109},{ 62,109},{ 88,111},{ 88,111},{ 80,112},{113, 85},{114, 87}, // 98
{114, 87},{116, 57},{116, 57},{ 62,119},{ 62,119},{ 88,121},{ 88,121}, // 105
{ 90,122},{123, 85},{124, 97},{124, 97},{126, 57},{126, 57},{ 62,129}, // 112
{ 62,129},{ 98,131},{ 98,131},{ 90,132},{133, 85},{134, 97},{134, 97}, // 119
{136, 57},{136, 57},{ 62,139},{ 62,139},{ 98,141},{ 98,141},{ 90,142}, // 126
{143, 95},{144, 97},{144, 97},{ 68, 57},{ 68, 57},{ 62, 81},{ 62, 81}, // 133
{ 98,147},{ 98,147},{100,148},{149, 95},{150,107},{150,107},{108,151}, // 140
{108,151},{100,152},{153, 95},{154,107},{108,155},{100,156},{157, 95}, // 147
{158,107},{108,159},{100,160},{161,105},{162,107},{108,163},{110,164}, // 154
{165,105},{166,117},{118,167},{110,168},{169,105},{170,117},{118,171}, // 161
{110,172},{173,105},{174,117},{118,175},{110,176},{177,105},{178,117}, // 168
{118,179},{110,180},{181,115},{182,117},{118,183},{120,184},{185,115}, // 175
{186,127},{128,187},{120,188},{189,115},{190,127},{128,191},{120,192}, // 182
{193,115},{194,127},{128,195},{120,196},{197,115},{198,127},{128,199}, // 189
{120,200},{201,115},{202,127},{128,203},{120,204},{205,115},{206,127}, // 196
{128,207},{120,208},{209,125},{210,127},{128,211},{130,212},{213,125}, // 203
{214,137},{138,215},{130,216},{217,125},{218,137},{138,219},{130,220}, // 210
{221,125},{222,137},{138,223},{130,224},{225,125},{226,137},{138,227}, // 217
{130,228},{229,125},{230,137},{138,231},{130,232},{233,125},{234,137}, // 224
{138,235},{130,236},{237,125},{238,137},{138,239},{130,240},{241,125}, // 231
{242,137},{138,243},{130,244},{245,135},{246,137},{138,247},{140,248}, // 238
{249,135},{250, 69},{ 80,251},{140,252},{249,135},{250, 69},{ 80,251}, // 245
{140,252},{  0,  0},{  0,  0},{  0,  0}};  // 252
#define nex(state,sel) State_table[state][sel]

//////////////////////////// StateMap //////////////////////////

// A StateMap maps a context to a probability.  Methods:
//
// Statemap sm(n) creates a StateMap with n contexts using 4*n bytes memory.
// sm.p(cx) converts state cx (0..n-1) to a probability (0..4095)
//     that the next y=1.
// sm.update(y) updates the prediction made by the last sm.p() with the
//     bit y (0..1) that followed it.
// lpaq1 does both in one call, p(y, cx).  The arithmetic is unchanged.

class StateMap {
protected:
  const int N;  // Number of contexts
  int cxt;      // Context of last prediction
  U32 *t;       // cxt -> prediction in high 22 bits, count in low 10 bits
  static int dt[1024];  // i -> 16K/(i+i+3)
public:
  StateMap(int n=256);

  // update the last prediction with bit y (0..1)
  void update(int y, int limit=1023) {
    assert(cxt>=0 && cxt<N);
    int n=t[cxt]&1023, p=t[cxt]>>10;  // count, prediction
    if (n<limit) ++t[cxt];
    else t[cxt]=t[cxt]&0xfffffc00|limit;
    t[cxt]+=(((y<<22)-p)>>3)*dt[n]&0xfffffc00;
  }

  // predict next bit in context cx
  int p(int cx) {
    assert(cx>=0 && cx<N);
    return t[cxt=cx]>>20;
  }

  // For the trace: 22 bit probability and count of the last context
  int P() const {return t[cxt]>>10;}
  int n() const {return t[cxt]&1023;}
};

int StateMap::dt[1024]={0};

StateMap::StateMap(int n): N(n), cxt(0) {
  alloc(t, N);
  for (int i=0; i<N; ++i)
    t[i]=1u<<31;
  if (dt[0]==0)
    for (int i=0; i<1024; ++i)
      dt[i]=16384/(i+i+3);
}

//////////////////////////// Mixer /////////////////////////////

// Mixer m(N, M) combines models using M neural networks with
//     N inputs each using 4*M*N bytes of memory.  It is used as follows:
// m.update(y) trains the network where the expected output is the
//     last bit, y.
// m.add(stretch(p)) inputs prediction from one of N models.  The
//     prediction should be positive to predict a 1 bit, negative for 0,
//     nominally -2K to 2K.
// m.set(cxt) selects cxt (0..M-1) as one of M neural networks to use.
// m.p() returns the output prediction that the next bit is 1 as a
//     12 bit number (0 to 4095).  The normal sequence per prediction is:
//
// - m.add(x) called N times with input x=(-2047..2047)
// - m.set(cxt) called once with cxt=(0..M-1)
// - m.p() called once to predict the next bit, returns 0..4095
// - m.update(y) called once for actual bit y=(0..1).

inline void train(int *t, int *w, int n, int err) {
  for (int i=0; i<n; ++i)
    w[i]+=t[i]*err+0x8000>>16;
}

inline int dot_product(int *t, int *w, int n) {
  int sum=0;
  for (int i=0; i<n; ++i)
    sum+=t[i]*w[i];
  return sum>>8;
}

class Mixer {
  const int N, M;  // max inputs, max contexts
  int* tx;         // N inputs
  int* wx;         // N*M weights
  int cxt;         // context
  int nx;          // Number of inputs in tx, 0 to N
  int pr;          // last result (scaled 12 bits)
public:
  Mixer(int n, int m);

  // Adjust weights to minimize coding cost of last prediction
  void update(int y) {
    int err=((y<<12)-pr)*7;
    assert(err>=-32768 && err<32768);
    train(&tx[0], &wx[cxt*N], N, err);
    nx=0;
  }

  // Input x (call up to N times)
  void add(int x) {
    assert(nx<N);
    tx[nx++]=x;
  }

  // Set a context
  void set(int cx) {
    assert(cx>=0 && cx<M);
    cxt=cx;
  }

  // predict next bit
  int p() {
    return pr=squash(dot_product(&tx[0], &wx[cxt*N], N)>>8);
  }

  // For the trace: the inputs and weights of the last prediction
  const int* inputs() const {return tx;}
  const int* weights() const {return &wx[cxt*N];}
};

Mixer::Mixer(int n, int m):
    N(n), M(m), tx(0), wx(0), cxt(0), nx(0), pr(2048) {
  assert(n>0 && N>0 && M>0);
  alloc(tx, N);
  alloc(wx, N*M);
}

//////////////////////////// Predictor /////////////////////////

// A Predictor estimates the probability that the next bit of
// uncompressed data is 1.  Methods:
// p() returns P(1) as a 12 bit number (0-4095).
// update(y) trains the predictor with the actual bit (0 or 1).

inline bool isletter(int c) {
  c&=255;
  return (c>=65 && c<=90) || (c>=97 && c<=122);
}

class Predictor {
  int pr;           // next prediction
  int c0;           // last 0-7 bits of the current byte with a leading 1
  std::string buf;  // whole bytes seen so far
  std::map<std::string, U8> t[6];  // per order: context, c0 -> bit history
  U8 *cp[6];        // the 6 bit histories selected for the next bit
  int order;        // nonzero bit histories among orders 2, 3, 4, 6
  int top;          // 3 high bits of the last whole byte
  StateMap sm[6];   // bit history -> probability, one per order
  Mixer m;
  int lerr, lw[6], lP[6], ln[6], lh[6];  // for the trace: last update
  void predict();
public:
  Predictor();
  int p() const {assert(pr>=0 && pr<4096); return pr;}
  void update(int y);
  void trace_predict();
  void trace_learn();
};

Predictor::Predictor(): pr(2048), c0(1), order(0), top(0), m(6, 80) {
  predict();
}

// Select the 6 bit histories for the next bit and mix their predictions
void Predictor::predict() {
  static const int len[5]={1, 2, 3, 4, 6};
  const int n=buf.size();
  for (int i=0; i<6; ++i) {
    std::string cxt;
    if (i<5)  // orders 1, 2, 3, 4, 6: the last len[i] whole bytes
      cxt=buf.substr(n>len[i] ? n-len[i] : 0);
    else {    // word: the run of letters ending the text, in lower case
      int j=n;
      while (j>0 && isletter(buf[j-1])) --j;
      for (; j<n; ++j) cxt+=char(buf[j]|32);
    }
    cxt+=char(c0);     // followed by the bits of the current byte
    cp[i]=&t[i][cxt];  // a context not seen before starts in state 0
  }
  order=0;
  for (int i=1; i<5; ++i)
    if (*cp[i]) ++order;
  top=n>0 ? (buf[n-1]&255)>>5 : 0;
  for (int i=0; i<6; ++i)
    m.add(stretch(sm[i].p(*cp[i])));
  m.set(order+10*top);
  pr=m.p();
}

void Predictor::update(int y) {
  assert(y==0 || y==1);

  // update model
  for (int i=0; i<6; ++i)
    *cp[i]=nex(*cp[i], y);
  m.update(y);
  for (int i=0; i<6; ++i)
    sm[i].update(y);
  if (tracef) {  // remember what was learned
    lerr=((y<<12)-pr)*7;
    for (int i=0; i<6; ++i) {
      lw[i]=m.weights()[i];
      lP[i]=sm[i].P();
      ln[i]=sm[i].n();
      lh[i]=*cp[i];
    }
  }

  // update context
  c0+=c0+y;
  if (c0>=256) {
    buf+=char(c0-256);
    c0=1;
  }
  predict();
}

// Trace the prediction about to be coded
void Predictor::trace_predict() {
  int a[6], dot=0;
  for (int i=0; i<6; ++i) a[i]=*cp[i];
  tr("states", a);
  for (int i=0; i<6; ++i) a[i]=sm[i].P()>>10;
  tr("p12", a);
  tr("st", m.inputs());
  fprintf(tracef, "\"set\":[%d,%d],", order, top);
  tr("w", m.weights());
  for (int i=0; i<6; ++i) dot+=m.inputs()[i]*m.weights()[i];
  fprintf(tracef, "\"dot\":%d,\"pr\":%d,", dot, pr);
}

// Trace what the last update() changed, and end the line
void Predictor::trace_learn() {
  fprintf(tracef, "\"err\":%d,", lerr);
  tr("w_new", lw);
  tr("P_new", lP);
  tr("n_new", ln);
  tr("hist_new", lh, "}\n");
}

//////////////////////////// Encoder ////////////////////////////

// An Encoder does arithmetic encoding.  Methods:
// Encoder(COMPRESS, f) creates encoder for compression to archive f, which
//     must be open past any header for writing in binary mode.
// Encoder(DECOMPRESS, f) creates encoder for decompression from archive f,
//     which must be open past any header for reading in binary mode.
// code(i) in COMPRESS mode compresses bit i (0 or 1) to file f.
// code() in DECOMPRESS mode returns the next decompressed bit from file f.
// compress(c) in COMPRESS mode compresses one byte.
// decompress() in DECOMPRESS mode decompresses and returns one byte.
// flush() should be called exactly once after compression is done and
//     before closing f.  It does nothing in DECOMPRESS mode.

typedef enum {COMPRESS, DECOMPRESS} Mode;
class Encoder {
private:
  Predictor predictor;
  const Mode mode;       // Compress or decompress?
  FILE* archive;         // Compressed data file
  U32 x1, x2;            // Range, initially [0, 1), scaled by 2^32
  U32 x;                 // Decompress mode: last 4 input bytes of archive
  int nbits;             // For the trace: number of bits coded
  std::string passed;    // For the trace: bytes passed so far, in hex

  // Compress bit y or return decompressed bit
  int code(int y=0) {
    int p=predictor.p();
    assert(p>=0 && p<4096);
    p+=p<2048;
    U32 xmid=x1 + (x2-x1>>12)*p + ((x2-x1&0xfff)*p>>12);
    assert(xmid>=x1 && xmid<x2);
    if (mode==DECOMPRESS) y=x<=xmid;
    if (tracef) {
      fprintf(tracef, "{\"bit\":%d,", ++nbits);
      predictor.trace_predict();
      fprintf(tracef, "\"pc\":%d,\"xmid\":%u,\"y\":%d,", p, xmid, y);
    }
    y ? (x2=xmid) : (x1=xmid+1);
    predictor.update(y);
    while (((x1^x2)&0xff000000)==0) {  // pass equal leading bytes of range
      if (mode==COMPRESS) putc(x2>>24, archive);
      if (tracef) {
        char h[4];
        sprintf(h, "%02X", x2>>24);
        passed+=h;
      }
      x1<<=8;
      x2=(x2<<8)+255;
      if (mode==DECOMPRESS) x=(x<<8)+(getc(archive)&255);  // EOF is OK
    }
    if (tracef) {
      fprintf(tracef, "\"x1\":%u,\"x2\":%u,\"out\":\"%s\",",
        x1, x2, passed.c_str());
      if (mode==DECOMPRESS) fprintf(tracef, "\"x\":%u,", x);
      predictor.trace_learn();
    }
    return y;
  }

public:
  Encoder(Mode m, FILE* f);
  void flush();  // call this when compression is finished

  // Compress one byte
  void compress(int c) {
    assert(mode==COMPRESS);
    for (int i=7; i>=0; --i)
      code((c>>i)&1);
  }

  // Decompress and return one byte
  int decompress() {
    int c=0;
    for (int i=0; i<8; ++i)
      c+=c+code();
    return c;
  }
};

Encoder::Encoder(Mode m, FILE* f):
    mode(m), archive(f), x1(0), x2(0xffffffff), x(0), nbits(0) {
  if (mode==DECOMPRESS) {  // x = first 4 bytes of archive
    for (int i=0; i<4; ++i)
      x=(x<<8)+(getc(archive)&255);
  }
}

void Encoder::flush() {
  if (mode==COMPRESS)
    putc(x1>>24, archive);  // Flush first unequal byte of range
}


//////////////////////////// User Interface ////////////////////////////

int main(int argc, char **argv) {

  // Check arguments
  if (argc<4 || argc>5 || (argv[1][0]!='c' && argv[1][0]!='d')) {
    printf(
      "lpaq1e, lpaq1 reduced for hand execution\n"
      "Derived from lpaq1 (C) 2007, Matt Mahoney\n"
      "Licensed under GPL, http://www.gnu.org/copyleft/gpl.html\n"
      "\n"
      "To compress:   lpaq1e c input output [trace]  (1 to 128 bytes)\n"
      "To decompress: lpaq1e d input output [trace]\n");
    return 1;
  }

  // Open files
  FILE *in=fopen(argv[2], "rb");
  if (!in) perror(argv[2]), exit(1);
  FILE *out=0;
  if (argc==5) {
    tracef=fopen(argv[4], "w");
    if (!tracef) perror(argv[4]), exit(1);
  }

  // Compress
  if (argv[1][0]=='c') {

    // Read the text and write the header: its length
    U8 text[129];
    int size=fread(text, 1, 129, in);
    if (size<1 || size>128) quit("input must be 1 to 128 bytes");
    out=fopen(argv[3], "wb");
    if (!out) perror(argv[3]), exit(1);
    putc(size, out);

    // Compress
    Encoder e(COMPRESS, out);
    for (int i=0; i<size; ++i)
      e.compress(text[i]);
    e.flush();
  }

  // Decompress
  else {

    // Read the header
    int size=getc(in);
    if (size<1 || size>128) quit("Bad length byte (not 1..128)");

    // Decompress
    out=fopen(argv[3], "wb");
    if (!out) perror(argv[3]), exit(1);
    Encoder e(DECOMPRESS, in);
    while (size-->0)
      putc(e.decompress(), out);
  }

  // Report result
  printf("%ld -> %ld\n", ftell(in), ftell(out));
  if (tracef) fclose(tracef);
  fclose(out);
  return 0;
}
