/**
 * Bridge test - proves Run and Stop work from the web page.
 *
 * Deliberately moves nothing: display and eye LEDs only, so it is safe
 * to start wherever the robot happens to be standing.
 *
 * @version 1.0
 */

#include "c-like.h"
#include "robot.h"

define( behavior(Main) )
{
	lcd_clear();
	lcd_write_string(1,1,"Run from bridge");
	led_on(LED_GREEN);
	msleep(1500);
	led_off(LED_ALL);
	led_blink(LED_YELLOW);
	msleep(2500);
	led_off(LED_ALL);
	lcd_clear();
	lcd_write_string(1,1,"Test finished");
}
