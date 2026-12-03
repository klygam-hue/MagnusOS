#include "arm64_boot.h"
#include "kernel.h"
static uint32_t number(const Fdt *t,uint32_t node,const char *name) {
    uint32_t n; const uint8_t *p=fdt_property(t,node,name,&n);
    return p && n==4?((uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3]):0;
}
int arm_ranges_overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t m) {
    if(!n || !m) return 0;
    if(a>UINT64_MAX-n || b>UINT64_MAX-m) return 1;
    return a<b+m && b<a+n;
}
int arm_fb_validate(const BootFramebuffer *f) {
    unsigned bpp=f && f->format==FB_RGB565?2:4;
    return f && f->format>=FB_XRGB8888 && f->format<=FB_RGB565 && f->address &&
        !(f->address&(bpp-1)) && f->width>=80 && f->height>=32 && f->width<=8192 && f->height<=8192 &&
        !(f->stride&(bpp-1)) && f->stride>=f->width*bpp && f->stride<=65536 &&
        f->bytes<=256u*1024u*1024u && (uint64_t)f->stride*f->height<=f->bytes &&
        f->address< (1ull<<47) && f->bytes<=(1ull<<47)-f->address;
}
uint32_t arm_fb_pixel(FbFormat format,uint32_t rgb) {
    unsigned r=(rgb>>16)&255,g=(rgb>>8)&255,b=rgb&255;
    if(format==FB_XBGR8888) return b<<16|g<<8|r;
    if(format==FB_XRGB2101010) return (r*1023/255)<<20|(g*1023/255)<<10|(b*1023/255);
    if(format==FB_RGB565) return (r>>3)<<11|(g>>2)<<5|(b>>3);
    return rgb&0xffffff;
}
static int enabled(const Fdt *t,uint32_t n) {
    uint32_t len; const void *status=fdt_property(t,n,"status",&len); char s[32];
    return !status || (fdt_string(t,n,"status",s,sizeof(s)) && (!strcmp(s,"okay") || !strcmp(s,"ok")));
}
int arm_boot_discover(const void *blob,size_t available,ArmBoot *out) {
    if(!out) return 0;
    *out=(ArmBoot){0}; Fdt t;
    if(!fdt_open(&t,blob,available)) return 0;
    fdt_string(&t,t.begin,"model",out->model,sizeof(out->model));
    uint32_t chosen=fdt_find(&t,"/chosen");
    /* m1n1 names the framebuffer node framebuffer@<address>. */
    for(uint32_t p=t.begin;p<t.end;) {
        const uint8_t *q=t.data+p;
        uint32_t token=(uint32_t)q[0]<<24|(uint32_t)q[1]<<16|(uint32_t)q[2]<<8|q[3];
        if(token==1) {
            if(fdt_compatible(&t,p,"simple-framebuffer") && fdt_parent(&t,p)==chosen && enabled(&t,p)) {
                BootFramebuffer f={0}; char format[32];
                if(fdt_register(&t,p,&f.address,&f.bytes) && fdt_string(&t,p,"format",format,sizeof(format))) {
                    if(!strcmp(format,"x8r8g8b8") || !strcmp(format,"a8r8g8b8")) f.format=FB_XRGB8888;
                    else if(!strcmp(format,"x8b8g8r8") || !strcmp(format,"a8b8g8r8")) f.format=FB_XBGR8888;
                    else if(!strcmp(format,"x2r10g10b10")) f.format=FB_XRGB2101010;
                    else if(!strcmp(format,"r5g6b5")) f.format=FB_RGB565;
                    f.width=number(&t,p,"width"); f.height=number(&t,p,"height"); f.stride=number(&t,p,"stride");
                    if(arm_fb_validate(&f)) out->fb=f;
                }
            }
            p+=4; while(t.data[p]) ++p; p=(p+4)&~3u;
        } else if(token==3) { uint32_t len=(uint32_t)q[4]<<24|(uint32_t)q[5]<<16|(uint32_t)q[6]<<8|q[7]; p=(p+12+len+3)&~3u; }
        else if(token==9) break;
        else p+=4;
    }
    char path[256];
    if(fdt_string(&t,chosen,"stdout-path",path,sizeof(path))) {
        for(unsigned i=0;path[i];++i) if(path[i]==':') { path[i]=0; break; }
        if(path[0]!='/') {
            char alias[256]; memcpy(alias,path,strlen(path)+1);
            if(!fdt_string(&t,fdt_find(&t,"/aliases"),alias,path,sizeof(path))) path[0]=0;
        }
        uint32_t uart=fdt_find(&t,path); uint64_t a,n;
        if(uart!=FDT_NONE && enabled(&t,uart) && fdt_register(&t,uart,&a,&n) && a && !(a&3) && a<(1ull<<47) && n>=0x100 && n<=0x10000 && a<=(1ull<<47)-n) {
            /* Use only the bootloader-configured UART and preserve its clock, pin mux, and baud rate. */
            if(fdt_compatible(&t,uart,"apple,s5l-uart")) out->uart_kind=1;
            else if(fdt_compatible(&t,uart,"arm,pl011")) out->uart_kind=2;
            if(out->uart_kind) out->uart=a;
        }
    }
    return 1;
}
