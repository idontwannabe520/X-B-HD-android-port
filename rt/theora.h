// Small Theora decoder (4:2:0), written from the published format description. Pictures are kept bottom row first, like the format does.
typedef struct Th Th;Th*th_new(const unsigned char*info,int ni,const unsigned char*setup,int ns);void th_free(Th*);
int th_packet(Th*,const unsigned char*p,int n); // 1 new picture, 0 repeat, -1 broken
void th_size(Th*,int*w,int*h);const unsigned char*th_plane(Th*,int pl,int*stride); // top row first (stride is negative)
