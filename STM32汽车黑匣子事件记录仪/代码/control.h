#ifndef CONTROL_H
#define CONTROL_H
#include <stdint.h>
#define COUNTS_PER_REV (24u*4u)
#define WHEEL_MM 2000u
static unsigned rpm10(unsigned edges,unsigned elapsed){
 return (edges*600000u+COUNTS_PER_REV*elapsed/2)/(COUNTS_PER_REV*elapsed);
}
static unsigned kmh10(unsigned r){
 return (r*WHEEL_MM*6u+50000u)/100000u;
}
/* PI with conditional integration, duty 0..799. Feedback in 0.1 RPM. */
static int regulate(int goal,int actual,unsigned elapsed){
 static int previous,integral;
 int err,base,next,duty;
 if(goal!=previous){integral=0;previous=goal;}
 if(!goal)return 0;
 if(goal<0)goal=-goal;
 err=goal*10-actual;
 base=goal*800/180+err*2/10;
 next=integral+err*8*(int)elapsed;
 if(next>7990000)next=7990000;
 if(next< -7990000)next=-7990000;
 duty=base+next/10000;
 if((duty<=799||err<0)&&(duty>=0||err>0))integral=next;
 if(duty<0)return 0;
 return duty>799?799:duty;
}
#endif
