#include <libpynq.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//stress calculations
#define MIN_CRYING_PERC 10 //!!! CANNOT be defined ??? can it???
#define MAX_CRYING_PERC 100
#define CONSTANT_CRYING_PERC 50 // crying constant above 50%

#define MIN_PULSE_BPM 60
#define MAX_PULSE_BPM 240

#define MIN_STRESS_PERC 10
#define MAX_STRESS_PERC 100

//stress matrix
#define MATRIX_SIZE 5

#define START_F 5 //always starts at A5, F5
#define START_A 5

//UART buses
#define PULSE_RX_PIN IO_AR13 //UART0 RX  <- Line 1
#define CRY_RX_PIN IO_AR12 //UART1 RX  <- Line 2
#define DM_TX_PIN IO_AR11 //UART0 TX  -> Line 3

//timing - adjust through testing
#define TICK_MS 200 //one tick = 200 ms
#define SMOOTH 5 // 5 ticks = 1s
#define MIN_WAIT_TICKS 25 //wait at least 5s after every move
#define IMPROVE_MIN 4.0f //move helped if stress dropped >=4%
#define PANIC_RISE 12.0f //stress rose >= 12% after a move -> go back at once
#define CALM_STRESS 15.0f //settled stress <= 15% -> baby calm, stop moving
#define CHECK_TICKS 10 // compare stress every 10 ticks = 2 s
#define SETTLE_BAND 1.0f // settled = changed <= 1% since the last check



//dF and dA are individual operations that take place in moving left or up, from a select point at f and a
int dF[2] = {-1, 0}; //left
int dA[2] = {0, -1}; //up

int inside(int F, int A) //check if cell exists
{
  if (F < 1 || F > MATRIX_SIZE || A < 1 || A > MATRIX_SIZE) {
    return 0;
  }
  return 1;
}

float stress_from_bpm(int bpm) //10 + (bpm-60)/2
{
  float s = MIN_STRESS_PERC + (bpm - MIN_PULSE_BPM) * (float)(MAX_STRESS_PERC - MIN_STRESS_PERC) / (MAX_PULSE_BPM - MIN_PULSE_BPM);
  if (s < MIN_STRESS_PERC)
    s = MIN_STRESS_PERC;
  if (s > MAX_STRESS_PERC)
    s = MAX_STRESS_PERC;
  return s;
}

float stress_from_cry(int cry) //10 + (cry-min_crying_perc)(40/(100-min_crying_perc))
{
  float s = MIN_STRESS_PERC + (cry - MIN_CRYING_PERC) * (float)(CONSTANT_CRYING_PERC - MIN_STRESS_PERC) / (MAX_CRYING_PERC - MIN_CRYING_PERC);
  if (s < MIN_STRESS_PERC)
    s = MIN_STRESS_PERC;
  if (s > CONSTANT_CRYING_PERC)
    s = CONSTANT_CRYING_PERC;
  return s;
}

float stress(int bpm, int cry)
{
  if (cry >= MAX_CRYING_PERC)
    return stress_from_bpm(bpm);
  return stress_from_cry(cry);
}
//no sensor synthesis, pulse still lags behind

float smoothed = 0;  //smoothed stress, kept between ticks
float smooth(float s)
{
  smoothed = smoothed + (s - smoothed) / SMOOTH;
  return smoothed;
}


//navigation variables
int tried[MATRIX_SIZE + 1][MATRIX_SIZE + 1][2]; //if tried[F][A][i] = 1: direction i from F,A already tried
int curF = START_F, curA = START_A; //cell the cradle is on
int prevF, prevA; //cell before the move
int testing = 0; //1 = we just made a test move and are waiting to judge it
int last_dir; //direction of that test move
float s_before; //settled stress before the test move
int ticks_here = 0; //ticks on the current cell
int calm = 0; //1 = baby calm, stop moving
//holy boolean logic

int pick_direction(int F, int A) //"what direction should we try next guys". returns a direction number, 1 or 0, -1 if theres nothing left and its joever.
{
  for (int i = 0; i < 2; i++) {
    if (inside(F + dF[i], A + dA[i]) && tried[F][A][i] != 1)
      return i;
  }
  return -1;
}

//i  dF  dA  direction
//0  -1   0   left
//1   0   -1   up
//holy table
//(F + dF[i], A + dA[i] is the neighbouring cell in direction i

float checkpoint = 0;
int has_settled(float s)
{
  if (ticks_here  % CHECK_TICKS != 0) { //only checks on ticks divisible by 10 with no remainder, hence modulo operator
    return 0;
  }

  float change = s - checkpoint; //how much stress changed from previous check
  checkpoint = s; //stores current value for next check

  if (change < 0) {
    change = -change;
  } //only magnitude matters not direction of change, holy scalar
  
  return change <= SETTLE_BAND; //at most 1 point of change in 2s means settled
}

void move_to(int F, int A) //actual movement, curF and curA are sent to MD
{
  curF = F;
  curA = A;
  ticks_here = 0; //restart stopwatch
}

void go_back(void) //move didnt help, undo it and never try it again
{
  tried[prevF][prevA][last_dir] = 1;
  testing = 0;
  move_to(prevF, prevA);
}

void try_next_direction(float s) //move from current cell
{
  int i = pick_direction(curF, curA);
  if (i == -1) { //if its tried all possible moves, i=-1, reset whole mechanism
    printf("it's over. no cells left to try. it has never been more over.\n");
    for (int F = 0; F <= MATRIX_SIZE; F++)
      for (int A = 0; A <= MATRIX_SIZE; A++)
        for (int d = 0; d < 2; d++)
          tried[F][A][d] = 0; //clears all tried's - erases history, basically
    move_to(START_F, START_A); //reset
    return;
  }
  prevF = curF; //currentF is stored in previousF
  prevA = curA; //currentA is stored in previousA
  s_before = s; //remember where stress s is now so we can compare it later
  last_dir = i; //last direction
  testing = 1; //testing is in process, judge once settled

  move_to(curF + dF[i], curA + dA[i]); //move
}

//LEFT TO DO: checking of baby stress
//will be done in one function: nav_step
//will set testing = 0; if move helped
//if calm enough, calm = 1;
//nav_step will account for all scenarios


void nav_step(float s)
{
  ticks_here++;
  int settled = has_settled(s);

  //calm, check if still calm when calm
  if (calm) {
    if (s > CALM_STRESS + PANIC_RISE)
      calm = 0; //return to calm=0 if s is higher than maximum calm stress by panic_rise
    return;
  }

  //panic
  if (testing && s > s_before + PANIC_RISE) {
    printf("panic at: F%d A%d\nmove back to: F%d A%d\n", curF, curA, prevF, prevA);
    go_back();
    return;
  }

  //wait
  if (ticks_here < MIN_WAIT_TICKS || !settled) {
    return;
  }

  //judge move
  if (testing) {
    if (s > s_before - IMPROVE_MIN) { //did not drop enough
      printf("F%d A%d: %.1f%% (was %.1f) no help -> back\n", curF, curA, s, s_before);
      go_back();
      return;
      }
      printf("F%d A%d: %.1f%% (was %.1f) helped\n", curF, curA, s, s_before);
      testing = 0;
    }

  //calm enough
  if (s <= CALM_STRESS) {
    printf("calm at F%d A%d\n", curF, curA);
    calm = 1; //this is the end...
    return;
  }

  //not calm enough
  else
    try_next_direction(s);

}



int decisionmaking_main(void) {

  switchbox_set_pin(IO_AR13, SWB_UART0_RX); //AR13 from pulse
  switchbox_set_pin(IO_AR12, SWB_UART1_RX);   //AR12 from crying
  switchbox_set_pin(DM_TX_PIN, SWB_UART0_TX);    //AR11 to motor drivers

  uart_init(UART0);
  uart_init(UART1);
  uart_reset_fifos(UART0);
  uart_reset_fifos(UART1);

  int bpm = 0;
  int cry = 0;
  int got_bpm = 0; //1 if bpm line is active
  int got_cry = 0; //1 if cry line is active

  while (1) {
    while (uart_has_data(UART0)) {
      int b = uart_recv(UART0);
      if (b != 0) {
        bpm = b;
        got_bpm = 1;
      }
    }

    while (uart_has_data(UART1)) {
      cry = uart_recv(UART1);
      got_cry = 1;
    }

    //launch once both received data
    if (got_bpm && got_cry)
      nav_step(smooth(stress(bpm, cry)));

    uart_send(UART0, (curF << 4) | curA); //FFFF AAAA

    static int t = 0;
    if (++t % 5 == 0) {
      printf("bpm %3d cry %3d stress %5.1f F%d A%d %s\n", bpm, cry, smoothed, curF, curA, testing ? "testing" : "");
    }

    sleep_msec(TICK_MS); //!!! tick length determined here
  }

  return 0;
}