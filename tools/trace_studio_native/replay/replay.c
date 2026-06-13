/* OpenMare native Trace Studio — replay.exe (thin CLI over replay_core).
 *
 *   replay.exe <container> --gamedir <winpath> [--dll ddraw_Dll_orig.dll]
 *       [--frame N --out out.raw] [--verify-dir <dir>]
 *
 * Must run via WSLInterop on the Windows host; it CDs to the game dir so the
 * real SGL renderer + the GOG ddraw.dll wrapper + assets resolve.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "replay_core.h"

static uint8_t *read_raw(const char *path, uint32_t *w, uint32_t *h)
{
    FILE *f=fopen(path,"rb"); if(!f) return NULL;
    if (fread(w,4,1,f)!=1||fread(h,4,1,f)!=1){ fclose(f); return NULL; }
    size_t n=(size_t)(*w)*(*h)*4; uint8_t *b=malloc(n);
    if (!b||fread(b,1,n,f)!=n){ free(b); fclose(f); return NULL; }
    fclose(f); return b;
}
static void write_raw(const char *path, const uint8_t *px, uint32_t w, uint32_t h)
{
    FILE *f=fopen(path,"wb"); if(!f) return;
    fwrite(&w,4,1,f); fwrite(&h,4,1,f); fwrite(px,1,(size_t)w*h*4,f); fclose(f);
}
/* compare replay vs reference on the VISIBLE channels (BGR; the secondary's alpha
 * is not a displayed channel — the viewer uploads X8R8G8B8 — so a bit-exact
 * VISUAL verdict ignores it). Reports RGB differing pixels + max delta, and the
 * count of alpha-only-differing pixels separately. Verdict = RGB-bit-exact. */
static int diff(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h,
                long *rgbpx, int *maxd, long *alphapx)
{
    long rp=0, ap=0; int md=0; size_t n=(size_t)w*h*4;
    for (size_t i=0;i<n;i+=4){
        int m=0; for(int k=0;k<3;k++){int d=a[i+k]-b[i+k];if(d<0)d=-d;if(d>m)m=d;}
        if(m>8) rp++; if(m>md)md=m;
        int da=a[i+3]-b[i+3]; if(da<0)da=-da; if(da>8 && m<=8) ap++;
    }
    *rgbpx=rp; *maxd=md; *alphapx=ap; return rp==0;
}

int main(int argc, char **argv)
{
    const char *container=NULL, *gamedir=NULL, *dll="ddraw_Dll_orig.dll", *out=NULL, *verifydir=NULL;
    int frame=-1, bench=0;
    for (int i=1;i<argc;i++){
        if (!strcmp(argv[i],"--gamedir")&&i+1<argc) gamedir=argv[++i];
        else if (!strcmp(argv[i],"--dll")&&i+1<argc) dll=argv[++i];
        else if (!strcmp(argv[i],"--frame")&&i+1<argc) frame=atoi(argv[++i]);
        else if (!strcmp(argv[i],"--out")&&i+1<argc) out=argv[++i];
        else if (!strcmp(argv[i],"--verify-dir")&&i+1<argc) verifydir=argv[++i];
        else if (!strcmp(argv[i],"--bench")&&i+1<argc) bench=atoi(argv[++i]);
        else if (argv[i][0]!='-') container=argv[i];
    }
    if (!container||!gamedir){ fprintf(stderr,"usage: replay.exe <container> --gamedir <winpath> [--dll D] [--frame N --out F] [--verify-dir D]\n"); return 2; }

    if (!SetCurrentDirectoryA(gamedir)) { fprintf(stderr,"chdir(%s) failed %lu\n",gamedir,GetLastError()); return 3; }
    SetDllDirectoryA(gamedir);

    char err[256]={0};
    OmReplay *R = omreplay_open(container, dll, err, sizeof err);
    if (!R){ fprintf(stderr,"omreplay_open failed: %s\n",err); return 4; }
    int n=omreplay_count(R), W=omreplay_width(R), H=omreplay_height(R);
    fprintf(stderr,"opened: %d frames, %dx%d readback\n",n,W,H);

    int rc=0;
    if (bench>0){
        int f = frame>=0?frame:0;
        omreplay_render(R,f);                       /* warm */
        LARGE_INTEGER fq,t0,t1; QueryPerformanceFrequency(&fq);
        double best=1e9,sum=0;
        for (int i=0;i<bench;i++){
            QueryPerformanceCounter(&t0);
            const uint8_t *px=omreplay_render(R,f);
            QueryPerformanceCounter(&t1);
            if(!px){fprintf(stderr,"render failed\n");rc=5;break;}
            double ms=(t1.QuadPart-t0.QuadPart)*1000.0/fq.QuadPart;
            if(ms<best)best=ms; sum+=ms;
        }
        fprintf(stderr,"== BENCH frame %d x%d: best=%.3f ms  mean=%.3f ms (%dx%d, %d calls) ==\n",
                f, bench, best, sum/bench, W, H, omreplay_calls(R,f));
    } else if (verifydir){
        long tot_rgb=0, tot_alpha=0; int worst=0, fails=0;
        for (int i=0;i<n;i++){
            const uint8_t *px = omreplay_render(R,i);
            if (!px){ fprintf(stderr,"frame %d: render FAILED\n",i); fails++; rc=5; continue; }
            char rp[512]; snprintf(rp,sizeof rp,"%s\\ref_%04d.raw",verifydir,i);
            uint32_t rw,rh; uint8_t *ref=read_raw(rp,&rw,&rh);
            if (!ref){ fprintf(stderr,"frame %d: no ref %s\n",i,rp); fails++; rc=5; continue; }
            if (rw!=(uint32_t)W||rh!=(uint32_t)H){ fprintf(stderr,"frame %d: dim mismatch %ux%u vs %dx%d\n",i,rw,rh,W,H); free(ref); fails++; rc=5; continue; }
            long rgb,al; int md; int ok=diff(px,ref,W,H,&rgb,&md,&al);
            fprintf(stderr,"frame %d: %s  rgb_gt8=%ld maxdelta=%d alpha_only=%ld\n",i, ok?"BIT-EXACT":"DIFF", rgb, md, al);
            tot_rgb+=rgb; tot_alpha+=al; if(md>worst)worst=md; if(!ok&&rc==0) rc=1;
            free(ref);
        }
        fprintf(stderr,"== SUMMARY: %d frames, total rgb_gt8=%ld, worst delta=%d, alpha_only=%ld, fails=%d ==\n",
                n, tot_rgb, worst, tot_alpha, fails);
    } else if (frame>=0 && out){
        const uint8_t *px=omreplay_render(R,frame);
        if (!px){ fprintf(stderr,"render frame %d failed\n",frame); rc=5; }
        else { write_raw(out,px,W,H); fprintf(stderr,"wrote %s (%dx%d)\n",out,W,H); }
    } else {
        fprintf(stderr,"nothing to do: give --verify-dir or --frame N --out F\n"); rc=2;
    }
    omreplay_close(R);
    return rc;
}
