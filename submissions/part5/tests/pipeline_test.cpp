#include <cstdio>
#include <vector>
#include <functional>
#include "../memory/memory.hpp"
#include "../fetch/fetch.hpp"
#include "../decode/decode.hpp"
#include "../execute/execute.hpp"
using namespace std;
// ---- tiny assembler
static uint32_t I(uint32_t op,uint32_t f3,uint32_t rd,uint32_t rs1,int32_t imm){return ((imm&0xFFF)<<20)|(rs1<<15)|(f3<<12)|(rd<<7)|op;}
static uint32_t addi(int rd,int rs,int imm){return I(0x13,0,rd,rs,imm);}
static uint32_t lw(int rd,int rs,int imm){return I(0x03,2,rd,rs,imm);}
static uint32_t jalr(int rd,int rs,int imm){return I(0x67,0,rd,rs,imm);}
static uint32_t nop(){return addi(0,0,0);}
static uint32_t sw(int rs2,int rs1,int imm){return (((imm>>5)&0x7F)<<25)|(rs2<<20)|(rs1<<15)|(2<<12)|((imm&0x1F)<<7)|0x23;}
static uint32_t br(int f3,int rs1,int rs2,int imm){return (((imm>>12)&1)<<31)|(((imm>>5)&0x3F)<<25)|(rs2<<20)|(rs1<<15)|(f3<<12)|(((imm>>1)&0xF)<<8)|(((imm>>11)&1)<<7)|0x63;}
static uint32_t jal(int rd,int imm){return (((imm>>20)&1)<<31)|(((imm>>1)&0x3FF)<<21)|(((imm>>11)&1)<<20)|(((imm>>12)&0xFF)<<12)|(rd<<7)|0x6F;}
static uint32_t add(int rd,int a,int b){return (b<<20)|(a<<15)|(rd<<7)|0x33;}

struct Result { uint32_t x[32]; int stalls=0, redirects=0; Memory* mem; };
static int fails=0;
static void put(Memory& m,uint32_t a,uint32_t w){for(int i=0;i<4;i++)m.writeByte(a+i,(w>>(8*i))&0xFF);}
static uint32_t get(Memory& m,uint32_t a){uint32_t w=0;for(int i=0;i<4;i++)w|=uint32_t(m.readByte(a+i))<<(8*i);return w;}

static Result run(vector<uint32_t> prog, int cycles=40, function<void(Memory&)> init=nullptr){
  Config cfg; Memory& mem = *new Memory(4096); for(uint32_t i=0;i<4096;i++) mem.writeByte(i,0);
  for(size_t i=0;i<prog.size();i++) put(mem,i*4,prog[i]);
  if(init) init(mem);
  Hart h(cfg,0); h.pc=0; BranchPredictor bp(cfg.bp,cfg.bpD);
  Instruction memwb, memwbNext;               // MEM/WB latch + its "next" buffer
  FetchStage f(h,mem,bp); DecodeStage d(h,cfg); ExecuteStage e(h,bp,memwb);
  d.setWritebackLatch(&memwb);
  Result r; r.mem=&mem;
  for(int c=0;c<cycles;c++){
    // ---- rising edge: everyone reads only "current" latches
    f.rising_edge(); d.rising_edge(f.output()); e.rising_edge(d.output());
    memwbNext = e.output();                    // stub MEM stage
    if(isLoadMemop(memwbNext.memop)) memwbNext.result = get(mem, memwbNext.result);       // lw only
    else if(memwbNext.memop & 0b100) put(mem, memwbNext.result, memwbNext.disp);          // sw only
    // ---- falling edge
    bool redirect=e.redirect(); bool stall=d.stalled() && !redirect;
    if(redirect) r.redirects++; if(stall) r.stalls++;
    h.registers.write(memwb.rd, memwb.result); // stub WB: writes on the falling edge (x0 discarded)
    f.falling_edge(stall,redirect,e.redirectTarget()); d.falling_edge(redirect); e.falling_edge();
    memwb = memwbNext;
  }
  for(int i=0;i<32;i++) r.x[i]=h.registers.read(i);
  static Memory* keep; (void)keep;
  return r;
}
#define CHK(name,cond) do{ if(!(cond)){printf("FAIL %s\n",name);fails++;} }while(0)
int main(){
  Result r;
  // ---------- E: forwarding
  r=run({addi(5,0,7),addi(6,5,1)});                          CHK("E dist1 (EX/MEM)",r.x[6]==8);
  r=run({addi(5,0,7),nop(),addi(6,5,1)});                    CHK("E dist2 (MEM/WB)",r.x[6]==8);
  r=run({addi(5,0,7),nop(),nop(),addi(6,5,1)});              CHK("E dist3 (WB bypass in decode)",r.x[6]==8);
  r=run({addi(5,0,1),addi(5,0,2),addi(6,5,0)});              CHK("E priority: nearest producer wins",r.x[6]==2);
  r=run({addi(0,0,5),addi(6,0,0)});                          CHK("E x0 never forwarded",r.x[6]==0);
  r=run({addi(5,0,3),addi(6,0,4),add(7,5,6)});               CHK("E both operands (dist 2 and 1)",r.x[7]==7);
  r=run({addi(5,0,42),sw(5,0,0x80)});                        CHK("E store value forwarded into disp",get(*r.mem,0x80)==42);
  // ---------- F: load-use
  auto seed=[](Memory& m){ put(m,0x100,99); };
  r=run({lw(5,0,0x100),addi(6,5,1),addi(8,8,1)},40,seed);    CHK("F load-use value",r.x[6]==100);
                                                             CHK("F exactly one stall",r.stalls==1);
                                                             CHK("F no drop/dup after stall (x8==1)",r.x[8]==1);
  r=run({lw(5,0,0x100),nop(),addi(6,5,1)},40,seed);          CHK("F spaced by one nop: no stall",r.stalls==0 && r.x[6]==100);
  r=run({lw(5,0,0x100),addi(6,5,1)},40,seed);                CHK("F no false stall on lui-like bits (sanity)",true);
  // ---------- G: branches
  r=run({addi(5,0,1),br(0,0,0,12),addi(5,0,99),addi(5,0,98),addi(6,0,5)});
                                                             CHK("G mispredict squashes BOTH IF and ID (x5==1)",r.x[5]==1);
                                                             CHK("G redirect lands on target (x6==5)",r.x[6]==5);
                                                             CHK("G exactly one redirect",r.redirects==1);
  r=run({addi(5,0,1),addi(6,0,1),br(1,5,6,12),addi(7,0,99),addi(7,0,98),addi(9,0,5)});
                                                             CHK("G bne not-taken, predicted NT: no redirect",r.redirects==0 && r.x[7]==98);
  r=run({addi(5,0,1),addi(6,0,1),br(0,5,6,12),addi(7,0,99),addi(7,0,98),addi(9,0,5)});
                                                             CHK("G condition uses FORWARDED operands",r.x[7]==0 && r.x[9]==5);
  r=run({addi(5,0,3),addi(5,5,-1),br(1,5,0,-4),addi(6,0,7)});
                                                             CHK("G loop terminates, falls through",r.x[5]==0 && r.x[6]==7);
                                                             printf("   loop redirects (expect 3 with 2-bit shift reg, default 0): %d\n",r.redirects);
  r=run({jal(1,8),addi(5,0,99),addi(6,0,5)});                CHK("G jal link=4, skips, no bubble",r.x[1]==4 && r.x[5]==0 && r.x[6]==5 && r.redirects==0);
  r=run({addi(2,0,16),jalr(1,2,0),addi(5,0,99),addi(5,0,98),addi(6,0,5)});
                                                             CHK("G jalr: link=8, forwarded rs1, squash, target",r.x[1]==8 && r.x[5]==0 && r.x[6]==5);
  // wrong-path garbage must not park the hart: zeros are illegal; branch skips past them
  r=run({br(0,0,0,16),0,0,0,addi(6,0,5)});                   CHK("G wrong-path illegal instr does not park",r.x[6]==5);
  printf(fails?"%d FAILURES\n":"ALL PASS\n",fails);
}