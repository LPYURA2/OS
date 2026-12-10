#ifndef STYLEOS_DEEP_DROP_PICKER_VIEW_H
#define STYLEOS_DEEP_DROP_PICKER_VIEW_H
#include <stdint.h>
#include <stdbool.h>
enum { DD133_PICK_ROWS=6, DD133_PICK_PREV=6, DD133_PICK_NEXT=7, DD133_PICK_UP=8 };
struct dd133_picker_page {
 char directory[256],names[DD133_PICK_ROWS][256];
 bool folder[DD133_PICK_ROWS],previous,next,up;
 unsigned count;
};
#endif
