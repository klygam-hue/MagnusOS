#include "arm64_boot.h"
#include "kernel.h"
/* Собственный ограниченный FDT reader. Все смещения проверяются до чтения. */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3]; }
static int range(uint32_t p,uint32_t n,uint32_t end) { return p<=end && n<=end-p; }
static int terminated(const uint8_t *p,uint32_t n) { for(uint32_t i=0;i<n;++i) if(!p[i]) return 1; return 0; }
static uint32_t next(const Fdt *t,uint32_t p) {
    uint32_t token=be32(t->data+p); p+=4;
    if(token==1) { while(t->data[p]) ++p; return (p+4)&~3u; }
    if(token==3) return (p+8+be32(t->data+p)+3)&~3u;
    return p;
}
int fdt_open(Fdt *t,const void *blob,size_t available) {
    if(!t) return 0;
    *t=(Fdt){0};
    if(!blob || available<40) return 0;
    const uint8_t *d=blob;
    uint32_t size=be32(d+4), begin=be32(d+8), strings=be32(d+12), reserve=be32(d+16);
    uint32_t sn=be32(d+32), bn=be32(d+36);
    if(be32(d)!=0xd00dfeed || size<40 || size>available || size>FDT_LIMIT ||
       be32(d+20)<17 || be32(d+24)>17 || begin<40 || strings<40 || reserve<40 ||
       (begin&3) || (reserve&7) || !range(begin,bn,size) || !range(strings,sn,size) ||
       !bn || !sn || (begin<strings+sn && strings<begin+bn)) return 0;
    uint32_t r=reserve;
    for(;;) {
        if(!range(r,16,size) || (r<begin+bn && begin<r+16) || (r<strings+sn && strings<r+16)) return 0;
        uint8_t any=0; for(unsigned i=0;i<16;++i) any|=d[r+i];
        r+=16; if(!any) break;
    }
    Fdt v={d,size,begin,begin+bn,strings,sn};
    uint32_t p=begin, depth=0, roots=0; int ended=0;
    while(range(p,4,v.end)) {
        uint32_t token=be32(d+p); p+=4;
        if(token==1) {
            if(!depth && roots++) return 0;
            if(++depth>32 || !terminated(d+p,v.end-p)) return 0;
            uint32_t n=0; while(d[p+n]) ++n;
            if(n>127 || (!roots && n) || (! (roots==1 && depth==1) && !n)) return 0;
            if(depth==1 && n) return 0;
            p=(p+n+4)&~3u;
            if(p>v.end) return 0;
        } else if(token==2) { if(!depth) return 0; --depth; }
        else if(token==3) {
            if(!depth || !range(p,8,v.end)) return 0;
            uint32_t n=be32(d+p), name=be32(d+p+4); p+=8;
            if(!range(p,n,v.end) || name>=sn || !terminated(d+strings+name,sn-name)) return 0;
            p=(p+n+3)&~3u; if(p>v.end) return 0;
        } else if(token==4) continue;
        else if(token==9) { if(depth || roots!=1) return 0; ended=1; break; }
        else return 0;
    }
    if(!ended) return 0;
    *t=v; return 1;
}
uint32_t fdt_find(const Fdt *t,const char *wanted) {
    if(!t || !t->data || !wanted || wanted[0]!='/') return FDT_NONE;
    char path[512]; uint32_t lengths[32],depth=0,used=0;
    for(uint32_t p=t->begin;p<t->end;p=next(t,p)) {
        uint32_t token=be32(t->data+p);
        if(token==1) {
            lengths[depth++]=used;
            const char *name=(const char *)t->data+p+4;
            if(depth==1) { path[0]='/'; used=1; }
            else {
                size_t n=strlen(name);
                if(used+n+2>sizeof(path)) return FDT_NONE;
                if(used>1) path[used++]='/';
                memcpy(path+used,name,n); used+=(uint32_t)n;
            }
            path[used]=0;
            if(!strcmp(path,wanted)) return p;
        } else if(token==2) used=lengths[--depth];
        else if(token==9) break;
    }
    return FDT_NONE;
}
const void *fdt_property(const Fdt *t,uint32_t node,const char *name,uint32_t *size) {
    if(size) *size=0;
    if(!t || !t->data || !name || node<t->begin || !range(node,4,t->end) || be32(t->data+node)!=1) return 0;
    unsigned depth=0;
    for(uint32_t p=next(t,node);p<t->end;p=next(t,p)) {
        uint32_t token=be32(t->data+p);
        if(token==1) ++depth;
        else if(token==2) { if(!depth) break; --depth; }
        else if(token==3 && !depth && !strcmp((const char *)t->data+t->strings+be32(t->data+p+8),name)) {
            if(size) *size=be32(t->data+p+4);
            return t->data+p+12;
        } else if(token==9) break;
    }
    return 0;
}
int fdt_string(const Fdt *t,uint32_t node,const char *name,char *out,size_t capacity) {
    uint32_t n; const char *p=fdt_property(t,node,name,&n);
    if(!out || !capacity) return 0;
    out[0]=0;
    if(!p || !n || p[n-1] || n>capacity) return 0;
    for(uint32_t i=0;i+1<n;++i) if((unsigned char)p[i]<32 || (unsigned char)p[i]>126) return 0;
    memcpy(out,p,n); return 1;
}
int fdt_compatible(const Fdt *t,uint32_t node,const char *name) {
    uint32_t n; const uint8_t *p=fdt_property(t,node,"compatible",&n);
    size_t len=strlen(name);
    if(!p || !n || p[n-1]) return 0;
    for(uint32_t i=0;i<n;) {
        uint32_t k=i; while(k<n && p[k]) ++k;
        if(k-i==len && !memcmp(p+i,name,len)) return 1;
        i=k+1;
    }
    return 0;
}
uint32_t fdt_parent(const Fdt *t,uint32_t node) {
    uint32_t stack[32],depth=0;
    for(uint32_t p=t->begin;p<t->end;p=next(t,p)) {
        uint32_t token=be32(t->data+p);
        if(token==1) { if(p==node) return depth?stack[depth-1]:FDT_NONE; stack[depth++]=p; }
        else if(token==2) --depth;
        else if(token==9) break;
    }
    return FDT_NONE;
}
static unsigned cells(const Fdt *t,uint32_t node,const char *name,unsigned fallback) {
    uint32_t n; const uint8_t *p=fdt_property(t,node,name,&n);
    return p && n==4?be32(p):fallback;
}
static uint64_t value(const uint8_t *p,unsigned count) {
    uint64_t v=0; while(count--) { v=(v<<32)|be32(p); p+=4; } return v;
}
int fdt_register(const Fdt *t,uint32_t node,uint64_t *address,uint64_t *bytes) {
    uint32_t bus=fdt_parent(t,node),n;
    if(bus==FDT_NONE || !address || !bytes) return 0;
    unsigned ac=cells(t,bus,"#address-cells",2),sc=cells(t,bus,"#size-cells",1);
    const uint8_t *reg=fdt_property(t,node,"reg",&n);
    if(!ac || ac>2 || !sc || sc>2 || !reg || n<(ac+sc)*4) return 0;
    uint64_t a=value(reg,ac),size=value(reg+ac*4,sc);
    if(!size || a>UINT64_MAX-size) return 0;
    while(bus!=t->begin) {
        uint32_t parent=fdt_parent(t,bus);
        if(parent==FDT_NONE) return 0;
        unsigned pac=cells(t,parent,"#address-cells",2);
        const uint8_t *ranges=fdt_property(t,bus,"ranges",&n);
        /* /chosen описывает физические адреса framebuffer в корневом пространстве. */
        if(!ranges && bus!=fdt_find(t,"/chosen")) return 0;
        if(pac<1 || pac>2 || ac<1 || ac>2 || sc<1 || sc>2) return 0;
        if(ranges && n) {
            unsigned step=(ac+pac+sc)*4; int found=0;
            if(n%step) return 0;
            for(uint32_t i=0;i<n;i+=step) {
                uint64_t child=value(ranges+i,ac),base=value(ranges+i+ac*4,pac),len=value(ranges+i+(ac+pac)*4,sc);
                if(a>=child && a-child<len && size<=len-(a-child) && base<=UINT64_MAX-(a-child)) {
                    a=base+(a-child); found=1; break;
                }
            }
            if(!found || a>UINT64_MAX-size) return 0;
        }
        bus=parent; ac=pac; sc=cells(t,bus,"#size-cells",1);
    }
    *address=a; *bytes=size; return 1;
}
