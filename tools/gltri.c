/* Off-screen GLES2 render check: EGL surfaceless + FBO, draw a red
 * triangle over a blue clear, read back pixels. No display involved. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <string.h>
#define W 256
#define H 256
static const char *vs = "attribute vec2 p; void main(){gl_Position=vec4(p,0.0,1.0);}";
static const char *fs = "precision mediump float; void main(){gl_FragColor=vec4(1.0,0.0,0.0,1.0);}";
static GLuint sh(GLenum t, const char *s){GLuint o=glCreateShader(t);glShaderSource(o,1,&s,0);glCompileShader(o);GLint k;glGetShaderiv(o,GL_COMPILE_STATUS,&k);if(!k){char l[512];glGetShaderInfoLog(o,512,0,l);printf("shader: %s\n",l);}return o;}
int main(void){
  PFNEGLGETPLATFORMDISPLAYEXTPROC gpd=(void*)eglGetProcAddress("eglGetPlatformDisplayEXT");
  EGLDisplay d=gpd(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,0);
  if(!eglInitialize(d,0,0)){puts("eglInitialize failed");return 1;}
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
  EGLContext c=eglCreateContext(d,EGL_NO_CONFIG_KHR,EGL_NO_CONTEXT,ca);
  if(!eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,c)){puts("makecurrent failed");return 1;}
  printf("renderer: %s\n",glGetString(GL_RENDERER));
  GLuint tex,fb;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
  glGenFramebuffers(1,&fb);glBindFramebuffer(GL_FRAMEBUFFER,fb);
  glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
  GLuint pr=glCreateProgram();glAttachShader(pr,sh(GL_VERTEX_SHADER,vs));glAttachShader(pr,sh(GL_FRAGMENT_SHADER,fs));
  glBindAttribLocation(pr,0,"p");glLinkProgram(pr);glUseProgram(pr);
  float v[]={-1,-1, 1,-1, -1,1};
  int frames=0;
  for(frames=0;frames<300;frames++){
    glViewport(0,0,W,H);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
    glVertexAttribPointer(0,2,GL_FLOAT,0,0,v);glEnableVertexAttribArray(0);glDrawArrays(GL_TRIANGLES,0,3);
    glFinish();
  }
  unsigned char px[W*H*4];glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,px);
  long red=0,blue=0,other=0;
  for(int i=0;i<W*H;i++){unsigned char*p=px+4*i;
    if(p[0]==255&&p[1]==0&&p[2]==0)red++;else if(p[0]==0&&p[1]==0&&p[2]==255)blue++;else other++;}
  printf("frames %d, glGetError 0x%x, pixels red %ld blue %ld other %ld\n",frames,glGetError(),red,blue,other);
  printf("corner(0,0)=%d,%d,%d  corner(255,255)=%d,%d,%d\n",px[0],px[1],px[2],px[(W*H-1)*4],px[(W*H-1)*4+1],px[(W*H-1)*4+2]);
  puts((red>30000&&blue>30000&&other<1000)?"RENDER: PASS":"RENDER: FAIL");
  return 0;
}
