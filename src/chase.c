/**
 *    Name:         chase.c
 *    Description:  See chase.h.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#include "chase.h"

#include <string.h>

#include "track.h"

/* Units a step. */
#define SPEED_START	FIX16(0.14)
#define SPEED_MOST	FIX16(0.31)
#define SPEED_RING	FIX16(0.0012)		/* more, at the most, for each ring up to RINGS_FAST */
#define RINGS_FAST	40
#define SPEED_MORE	FIX16(0.0012)
#define SPEED_HURT	FIX16(0.12)
#define ASIDE_MORE	FIX16(0.011)
#define ASIDE_MOST	FIX16(0.105)
#define ASIDE_LEAST	(TRACK_HALF - FIX16(0.45))
#define JUMP_SPEED	FIX16(0.145)
#define JUMP_FALL	FIX16(0.0078)
#define LEGS_TURN	13000			/* for each unit that he goes */
#define TAILS_LATE	10			/* steps after Sonic */
#define TAILS_ASIDE	FIX16(1.05)

#define TOUCH_RING	FIX16(0.62)
#define TOUCH_BOMB	FIX16(0.52)
#define TOUCH_HIGH	FIX16(0.62)
#define HURT_STEPS	100
#define HURT_RINGS	10

#define RAIDER_SPEED	FIX16(0.262)
#define RAIDER_FAST	FIX16(0.46)		/* after a hit, until it is far */
#define RAIDER_AWAY	FIX16(26.0)
#define RAIDER_TOUCH	FIX16(1.5)
#define RAIDER_SHAKEN	50
#define BOMB_STEPS	75
#define BOMB_NEAREST	FIX16(9.0)
#define BURST_STEPS	24

#define LAP		(TRACK_SEGMENTS * TRACK_LENGTH)
#define PAST_STEPS	32

chase_t chase;

static chase_runner_t _past[PAST_STEPS];
static fix16_t _aside_speed, _up_speed;
static uint32_t _count, _bomb_wait;
static bool _raider_flees, _tails_right;

void
chase_start(void)
{
	memset(&chase, 0, sizeof(chase));
	memset(_past, 0, sizeof(_past));
	_aside_speed = _up_speed = 0;
	_count = 0;
	_bomb_wait = BOMB_STEPS;
	_raider_flees = false;
	_tails_right = true;
	chase.speed = SPEED_START;
	chase.gap = FIX16(20.0);
	chase.raider_hits = CHASE_HITS;
	track_things_reset();
}

static fix16_t
_abs(fix16_t of)
{
	return (of < 0) ? -of : of;
}

static void
_burst_add(fix16_t ahead, fix16_t across, fix16_t up)
{
	chase_thing_t *oldest = &chase.bursts[0];

	for (uint32_t i = 0; i < CHASE_BURSTS; i++) {
		if (!chase.bursts[i].on) {
			oldest = &chase.bursts[i];
			break;
		}
		oldest = (chase.bursts[i].steps > oldest->steps) ? &chase.bursts[i] : oldest;
	}
	*oldest = (chase_thing_t){ .on = true, .ahead = ahead, .across = across, .up = up };
}

static void
_runner_step(int32_t aside, bool jump)
{
	chase_runner_t * const sonic = &chase.sonic;

	if (aside != 0) {
		_aside_speed += aside * ASIDE_MORE;
	} else {
		_aside_speed -= _aside_speed / 5;
	}
	_aside_speed = (_aside_speed > ASIDE_MOST) ? ASIDE_MOST : ((_aside_speed < -ASIDE_MOST) ? -ASIDE_MOST : _aside_speed);
	sonic->across += _aside_speed;
	if (_abs(sonic->across) > ASIDE_LEAST) {
		sonic->across = (sonic->across > 0) ? ASIDE_LEAST : -ASIDE_LEAST;
		_aside_speed = 0;
	}
	if (jump && !sonic->jumping) {
		sonic->jumping = true;
		_up_speed = JUMP_SPEED;
	}
	if (sonic->jumping) {
		sonic->up += _up_speed;
		_up_speed -= JUMP_FALL;
		if (sonic->up <= 0) {
			sonic->up = 0;
			sonic->jumping = false;
		}
	}
	/* Tails does what Sonic did, at his side: the one towards the middle of the road. */
	const chase_runner_t was = _past[(_count - TAILS_LATE) % PAST_STEPS];
	const fix16_t to = was.across + ((_tails_right) ? TAILS_ASIDE : -TAILS_ASIDE);

	_tails_right = (was.across > FIX16(1.2)) ? false : ((was.across < FIX16(-1.2)) ? true : _tails_right);
	chase.tails.up = was.up;
	chase.tails.jumping = was.jumping;
	chase.tails.across += (to - chase.tails.across) / 10;
	_past[_count % PAST_STEPS] = *sonic;
	_count++;
}

static void
_hurt(void)
{
	chase.hurt = HURT_STEPS;
	chase.speed = SPEED_HURT;
	chase.rings = (chase.rings > HURT_RINGS) ? (chase.rings - HURT_RINGS) : 0;
}

/* The things of the road's segments that he goes over in this step. */
static void
_things_touch(fix16_t before, fix16_t after)
{
	const bool low = chase.sonic.up < TOUCH_HIGH;

	for (int32_t s = before / TRACK_LENGTH; s <= (after / TRACK_LENGTH); s++) {
		const fix16_t at = s * TRACK_LENGTH;

		if ((at < before) || (at >= after)) {
			continue;
		}

		track_things_t * const things = &track_things[s % TRACK_SEGMENTS];

		for (uint32_t lane = 0; low && (lane < TRACK_LANES); lane++) {
			const uint8_t bit = (uint8_t)(1U << lane);
			const fix16_t away = _abs(chase.sonic.across - track_lane_get(lane));

			if (((things->rings & bit) != 0) && (away < TOUCH_RING)) {
				things->rings &= (uint8_t)~bit;
				chase.rings++;
			}
			if (((things->bombs & bit) != 0) && (away < TOUCH_BOMB) && (chase.hurt == 0)) {
				things->bombs &= (uint8_t)~bit;
				_burst_add(0, track_lane_get(lane), FIX16(0.3));
				_hurt();
			}
		}
		/* What was left behind is there in the next lap. */
	}
}

static void
_bombs_step(void)
{
	for (uint32_t i = 0; i < CHASE_BOMBS; i++) {
		chase_thing_t * const bomb = &chase.bombs[i];

		if (!bomb->on) {
			continue;
		}

		const fix16_t before = bomb->ahead;

		bomb->ahead -= chase.speed;
		if (bomb->up > 0) {
			bomb->up -= FIX16(0.03);
			bomb->up = (bomb->up < 0) ? 0 : bomb->up;
		}
		if ((before > 0) && (bomb->ahead <= 0) && (chase.sonic.up < TOUCH_HIGH) && (chase.hurt == 0) &&
		    (_abs(chase.sonic.across - bomb->across) < TOUCH_BOMB)) {
			bomb->on = false;
			_burst_add(0, bomb->across, FIX16(0.3));
			_hurt();
		} else if (bomb->ahead < FIX16(-4.0)) {
			bomb->on = false;
		}
	}
	for (uint32_t i = 0; i < CHASE_BURSTS; i++) {
		chase_thing_t * const burst = &chase.bursts[i];

		if (burst->on && (++burst->steps >= BURST_STEPS)) {
			burst->on = false;
		}
	}
}

static void
_raider_step(void)
{
	fix16_t sine, cosine;

	fix16_sincos((angle_t)(_count * 260), &sine, &cosine);
	chase.raider_across = fix16_mul(sine, FIX16(1.9));
	if (chase.raider_shaken > 0) {
		chase.raider_shaken--;
	}
	if (_raider_flees && (chase.gap > RAIDER_AWAY)) {
		_raider_flees = false;
	}
	chase.gap += (_raider_flees ? RAIDER_FAST : RAIDER_SPEED) - chase.speed;
	chase.gap = (chase.gap > CHASE_GAP_MOST) ? CHASE_GAP_MOST : chase.gap;
	if (chase.gap < RAIDER_TOUCH) {
		_burst_add(chase.gap, chase.raider_across, FIX16(0.8));
		chase.raider_shaken = RAIDER_SHAKEN;
		chase.raider_hits--;
		_raider_flees = true;
		if (chase.raider_hits == 0) {
			chase.stage = CHASE_CAUGHT;
			chase.steps = 0;
		}
		return;
	}
	if ((--_bomb_wait == 0) || _raider_flees) {
		_bomb_wait = BOMB_STEPS;
		for (uint32_t i = 0; (i < CHASE_BOMBS) && !_raider_flees && (chase.gap > BOMB_NEAREST); i++) {
			if (!chase.bombs[i].on) {
				chase.bombs[i] = (chase_thing_t){ .on = true, .ahead = chase.gap - FIX16(1.0), .across = chase.raider_across, .up = FIX16(0.6) };
				break;
			}
		}
	}
}

void
chase_step(int32_t aside, bool jump)
{
	const fix16_t most = SPEED_MOST - ((RINGS_FAST - (int32_t)((chase.rings < RINGS_FAST) ? chase.rings : RINGS_FAST)) * (SPEED_RING / 2));
	const fix16_t before = chase.along;

	chase.steps++;
	if (chase.stage == CHASE_CAUGHT) {
		chase.speed -= chase.speed / 90;
		chase.gap = RAIDER_TOUCH + ((int32_t)chase.steps * FIX16(0.02));
		if (((chase.steps % 20) == 1) && (chase.steps < 140)) {
			_burst_add(chase.gap, chase.raider_across + (((int32_t)(chase.steps % 3) - 1) * FIX16(0.5)), FIX16(0.4) + ((chase.steps % 5) * FIX16(0.2)));
		}
	} else {
		chase.speed += (chase.speed < most) ? SPEED_MORE : -SPEED_MORE;
		_raider_step();
	}
	_runner_step(aside, jump);
	chase.along += chase.speed;
	chase.legs += (uint32_t)((chase.speed >> 4) * LEGS_TURN) >> 12;
	if (chase.hurt > 0) {
		chase.hurt--;
	}
	if (chase.stage == CHASE_RUN) {
		_things_touch(before, chase.along);
	}
	_bombs_step();
	if (chase.along >= LAP) {
		chase.along -= LAP;
		track_things_reset();
	}
}

/* The nearest thing ahead says where to go: to a ring's lane, or off a bomb's, over it if it is too near. */
void
chase_pilot(int32_t *aside, bool *jump)
{
	const int32_t at = chase.along / TRACK_LENGTH;
	fix16_t to = chase.sonic.across;
	bool found = false;

	*jump = false;
	for (int32_t s = 1; (s < 9) && !found; s++) {
		const track_things_t * const things = &track_things[(at + s) % TRACK_SEGMENTS];

		for (uint32_t lane = 0; lane < TRACK_LANES; lane++) {
			const fix16_t place = track_lane_get(lane);

			if ((things->bombs & (1U << lane)) != 0) {
				if ((s <= 2) && (_abs(place - chase.sonic.across) < FIX16(0.7))) {
					*jump = true;
				}
			} else if (((things->rings & (1U << lane)) != 0) && (!found || (_abs(place - chase.sonic.across) < _abs(to - chase.sonic.across)))) {
				to = place;
				found = true;
			}
		}
	}
	for (uint32_t i = 0; i < CHASE_BOMBS; i++) {
		const chase_thing_t * const bomb = &chase.bombs[i];

		if (bomb->on && (bomb->ahead > 0) && (bomb->ahead < FIX16(2.8)) && (_abs(bomb->across - chase.sonic.across) < FIX16(0.7))) {
			*jump = true;
		}
	}
	if (!found && (chase.gap < FIX16(8.0))) {
		to = chase.raider_across;
	}
	*aside = ((to - chase.sonic.across) > FIX16(0.18)) ? 1 : (((to - chase.sonic.across) < FIX16(-0.18)) ? -1 : 0);
}
