#include "pid.h"
#include "main.h"
#include "bsp_lcd1602.h"

void PID_Iterate(PID_State_Def *state)
{
    float error;
    float derivative;

    // calculate difference between desired and actual values (the error)
    error = state->target - state->actual;

    // calculate and update integral

    state->integral += (error);
    /* »ý·ÖÏÞ·ù */
    if (state->integral >= 86)
    {
        state->integral = 86;
    }
    else if (state->integral < -86)
    {
        state->integral = -86;
    }
    
    // calculate derivative
    derivative = (error - state->previous_error);

    // calculate output value according to algorithm
    state->output = (
        (kp * error) + (ki * state->integral) + (kd * derivative)
    );

    if (state->output >= 1000)
    {
        state->output = 1000;
    }
    else if (state->output < 10)
    {
        state->output = 10;
    }

    // update state.previous_error to the error value calculated on this iteration
    state->previous_error = error;
    // return the state struct reflecting the calculations
    // return state;
}
