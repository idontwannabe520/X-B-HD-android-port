// Converts the player's own cutscenes once: Theora is decoded here, the phone's video hardware makes the new file.
#define CV_N 19
extern const char*const CV_NAME[CV_N];
typedef struct{int running,ready,todo,failed;float part;char err[160];}CvState; // ready: converted; todo: original there, not converted; part: 0..1 of the whole job
void cv_look(const char*own,const char*game,CvState*s); // counts files and adds the state of a running job
int cv_start(const char*own,const char*game);void cv_stop(void); // stop waits until the threads are gone
