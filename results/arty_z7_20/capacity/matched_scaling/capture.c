#define _GNU_SOURCE
#include <stdint.h>
#ifdef __linux__
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#endif
#include "xfcs_mpc_hw.h"

enum { CAP = 5461, PACKED = (CAP+3)/4, CHUNK = 16384, CLOCK_HZ = 325000000 };
#ifdef CHECK_DEADLINE_GAP
static const unsigned sizes[] = {5,6,7};
#else
static const unsigned sizes[] = {1,2,4,8,9,16,32,64,128,256,512,1024,2048,4096,5460,5461};
#endif
struct fixture {
    uint32_t input[2][CAP*6], gold_cost[2][CAP];
    uint8_t gold_index[2][PACKED*4];
    uint32_t out_cost[CAP], out_index[PACKED];
};
#ifdef __linux__
static struct fixture staged;
static volatile uint32_t *mmio;
#define DATA (&staged)
#define REG(off) (mmio+(off)/4)
#else
#define DATA ((volatile struct fixture *)0x10000000u)
#define REG(off) ((volatile uint32_t *)(0x40000000u + (off)))
#endif
#define MAIL ((volatile uint32_t *)0xffff7000u)
enum { GROUPS = sizeof(sizes)/sizeof(sizes[0]), BLOCKS = (sizeof(struct fixture)+CHUNK-1)/CHUNK };
struct sample { uint32_t full, core; };
struct capture {
    uint32_t magic, status, checked, measured, size, pass, frame, slot;
    struct sample samples[GROUPS][10][2];
};
__attribute__((section(".results"),used)) static volatile struct capture res;
_Static_assert(sizeof(res) == 32 + GROUPS*160 && BLOCKS == 21, "capture layout");
_Static_assert(XFCS_MPC_CTRL_DEPTH_IDX_OUT == CAP, "wrong AXI header");

static void barrier(void) { __asm__ volatile("dsb sy" ::: "memory"); }
static unsigned ticks(void) {
    barrier();
#ifdef __linux__
    struct timespec stamp;
    if (clock_gettime(CLOCK_MONOTONIC_RAW,&stamp)) _exit(70);
    unsigned value=(unsigned)stamp.tv_sec*1000000000u+(unsigned)stamp.tv_nsec;
#else
    unsigned value = *(volatile uint32_t *)0xf8f00200u;
#endif
    __asm__ volatile("isb" ::: "memory");
    return value;
}
static unsigned sweep(void) {
    res.checked=0; res.measured=0;
#ifndef __linux__
    if ((*(volatile uint32_t *)0xf8000100u & 0x7f011u) != 0x1a000u ||
        (*(volatile uint32_t *)0xf8000120u & 0x3f30u) != 0x200u ||
        (*(volatile uint32_t *)0xf8000170u & 0x03f03f30u) != 0x00200500u ||
        !(*(volatile uint32_t *)0xf80001c4u & 1u) ||
        (*(volatile uint32_t *)0xf8f00208u & 0xff01u) != 1) return 1;
#endif
    for (unsigned g=0;g<GROUPS;g++) {
        unsigned n=sizes[g];
        res.size=n;
        for (unsigned pass=0;pass<=10;pass++) {
            for (unsigned f=0;f<2;f++) {
                res.pass=pass; res.frame=f; res.slot=~0u;
                unsigned t0=ticks();
                if (!(*REG(XFCS_MPC_CTRL_ADDR_AP_CTRL)&4u)) return 2;
                *REG(XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA)=n;
                for (unsigned i=0;i<6*n;i++) REG(XFCS_MPC_CTRL_ADDR_X_BASE)[i]=DATA->input[f][i];
                *REG(XFCS_MPC_CTRL_ADDR_RESET_DATA)=(f==0);
                unsigned t1=ticks();
                *REG(XFCS_MPC_CTRL_ADDR_AP_CTRL)=1;
                while (!(*REG(XFCS_MPC_CTRL_ADDR_AP_CTRL)&2u)) {
                    if (ticks()-t1>150000000u) return 3;
                }
                unsigned t2=ticks();
                for (unsigned i=0;i<(n+3)/4;i++) DATA->out_index[i]=REG(XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE)[i];
                for (unsigned i=0;i<n;i++) DATA->out_cost[i]=REG(XFCS_MPC_CTRL_ADDR_COST_OUT_BASE)[i];
                unsigned t3=ticks();
                for (unsigned j=0;j<n;j++) {
                    uint8_t index=DATA->out_index[j/4]>>(8*(j%4));
                    if (index!=DATA->gold_index[f][j] || DATA->out_cost[j]!=DATA->gold_cost[f][j]) {
                        res.slot=j; return 4;
                    }
                }
                res.checked+=n;
                if (pass) {
                    res.samples[g][pass-1][f].full=t3-t0;
                    res.samples[g][pass-1][f].core=t2-t1;
                    res.measured++;
                }
            }
        }
    }
    return 0;
}

#ifdef __linux__
static int read_words(const char *file, volatile uint32_t *dst, unsigned count) {
    FILE *f=fopen(file,"rb");
    if (!f) return 0;
    for (unsigned j=0;j<count;j++) {
        uint32_t v;
        if (fread(&v,4,1,f)!=1) {fclose(f); return 0;}
        dst[j]=v;
    }
    int ok=fgetc(f)==EOF && !ferror(f);
    fclose(f);
    return ok;
}
int main(void) {
    cpu_set_t mask;
    CPU_ZERO(&mask); CPU_SET(0,&mask);
    if (sched_setaffinity(0,sizeof(mask),&mask)) {perror("CPU affinity"); return 1;}
    FILE *f=fopen("fixture.bin","rb");
    if (!f || fread(&staged,1,sizeof(staged),f)!=sizeof(staged)) return 2;
    fclose(f);
    int fd=open("/dev/mem",O_RDWR|O_SYNC);
    if (fd<0) {perror("/dev/mem"); return 2;}
    mmio=mmap(NULL,0x80000,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0x40000000);
    close(fd);
    if (mmio==MAP_FAILED) {perror("AXI mapping"); return 3;}
    if (!read_words("params.bin",REG(XFCS_MPC_CTRL_ADDR_PAR_BASE),CAP*8) ||
        !read_words("weights.bin",REG(XFCS_MPC_CTRL_ADDR_W_BASE),5) ||
        !read_words("seeds.bin",REG(XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE),PACKED)) return 4;
    barrier();
    unsigned status=sweep();
    res.status=status; res.magic=0x4650434cu;
    f=fopen("results.bin","wb");
    if (!f || fwrite((const void *)&res,1,sizeof(res),f)!=sizeof(res) || fclose(f)) return 5;
    printf("status=%u measured=%u checked=%u n=%u pass=%u frame=%u slot=%u\n",
           status,res.measured,res.checked,res.size,res.pass,res.frame,res.slot);
    munmap((void *)mmio,0x80000);
    return status!=0;
}
#else
// CPU-mediated DDR access preserves the suspended application's cache view.
// The debugger only transports OCM mailbox chunks, outside the timed sweep.
unsigned run_benchmark(unsigned op) {
    if (op==0) return sweep();
    unsigned block=(op&0xffu);
    if (block>=BLOCKS || (op>>8)>2 || !(op>>8)) return 5;
    volatile uint32_t *ddr=(volatile uint32_t *)DATA + block*(CHUNK/4);
    if ((op>>8)==1) {
        for (unsigned k=0;k<CHUNK/4;k++) MAIL[k]=ddr[k];
    } else {
        for (unsigned p=(unsigned)MAIL;p<(unsigned)MAIL+CHUNK;p+=32)
            __asm__ volatile("mcr p15,0,%0,c7,c6,1"::"r"(p):"memory");
        barrier();
        for (unsigned k=0;k<CHUNK/4;k++) ddr[k]=MAIL[k];
    }
    return 0;
}
void publish_result(unsigned status) {
    res.status=status; res.magic=0x46504341u;
    for (unsigned p=0xffff1000u;p<0xffffc000u;p+=32)
        __asm__ volatile("mcr p15,0,%0,c7,c14,1"::"r"(p):"memory");
    barrier();
}
#endif
