#ifndef __PID_H
#define __PID_H

typedef struct pid_state {
    /*
        * struct PID_State
        * 
        * Struct storing the current state of a PID Controller.
        * This is used as the input value to the PID algorithm function, which also
        * returns a PID_State struct reflecting the adjustments suggested by the algorithm.
        * 
        * NOTE: The output field in this struct is set by the PID algorithm function, and
        * is ignored in the actual calculations.
        */
    float actual; // The actual reading as measured
    float target; // The desired reading
    // float time_delta; // Time since last sample/calculation - should be set when updating state
    // // The previously calculated error between actual and target (zero initially)
    float last_error; //Error[-1]
    float previous_error; //Error[-2]
    float integral; // Sum of integral error over time
    float output; // the modified output value calculated by the algorithm, to compensate for error
} PID_State_Def;

void PID_Iterate(PID_State_Def *state);

#endif /* __PID_H */
