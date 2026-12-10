#include <libpynq.h>
#include <decisionmaking.h>
#include <menu_img.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


//functions for GUI
void drawCursor(int pos, display_t *display, uint16_t colour){
  int x = 40;
  int width = 6;
  int y[5] = {71, 86, 101, 116, 158 };
  displayDrawTriangle(display, x , y[pos], x - width, y[pos] - width, x - width, y[pos] + width, colour);
}

int moveCursor(int pos, int input, display_t *display){
  int lowLimit = 0;
  int upLimit = 4;
  int newPos = pos + input;
  if (newPos < lowLimit || newPos > upLimit){
    return pos;
  }
  drawCursor(pos, display, RGB_BLACK);
  drawCursor(newPos, display, RGB_WHITE);
  return newPos;
}

int main(void) {
  //initializes PYNQ
  pynq_init();
  buttons_init();
  switches_init();
  display_t display;
  display_init(&display);
  displayFillScreen(&display, RGB_BLACK);
  
  //startup

  displayDrawFrame(&display, startup_rgb565);
  sleep_msec(4500);
  //initializes home screen
  displayDrawFrame(&display, baselayer_rgb565);
  int cursorPos = 0;
  drawCursor(cursorPos, &display, RGB_WHITE);
  
  //variables
  int actions[2] = {1, -1};
  int prevButtonState[4] = {BUTTON_NOT_PUSHED , BUTTON_NOT_PUSHED, BUTTON_NOT_PUSHED, BUTTON_NOT_PUSHED}; 
  
  //Main program loop
  while(1){
    int destroy = 0;
    //checks for button being released
    for (int i = 0; i < 4 ; i++){
      int currentState = get_button_state(i);
      if (currentState < prevButtonState[i]){ //if button is released
        if (i == 1 || i ==2){  //up down button functionality
          cursorPos = moveCursor(cursorPos, actions[i-1], &display);
        }
        else if (i == 3){     //select button functionality
          switch(cursorPos){  //cases for menu options
            case 0: decisionmaking_main();
              break;
            case 1:
              break;
            case 2:
              break;
            case 3:
              break;
            case 4: destroy = 1;
              break;
          }
          if (destroy==1){break;}
        }
       }
      prevButtonState[i] = currentState;
    }
    if (destroy ==1){break;}
    //switch 1 program exit
    if (get_switch_state(1) == SWITCH_OFF){break;}
  }
  displayFillScreen(&display, RGB_BLACK);
  display_destroy(&display);
  switches_destroy();
  buttons_destroy();
  pynq_destroy();
  return EXIT_SUCCESS;
}