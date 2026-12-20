/*
** The random numbers of the original DOS games (C&C 1.22, built with Watcom C), so that
** a null-modem game with one stays in step: the same draws, in the same order.
*/
#ifndef DOSRAND_H
#define DOSRAND_H

/* Watcom's srand/rand: the game's critical random numbers (IRandom, Random_Pick). */
void DOS_Srand(unsigned int seed);
int DOS_Rand_At(const char* file, int line);
#define DOS_Rand() DOS_Rand_At(__FILE__, __LINE__)

/* IRandom over DOS_Rand: a mask over the range, drawn again until it fits. */
int DOS_IRandom_At(int minval, int maxval, const char* file, int line);
#define DOS_IRandom(minval, maxval) DOS_IRandom_At((minval), (maxval), __FILE__, __LINE__)

/*
** With DosRandTrace set, the first draws after each DOS_Srand go to the debug log with
** where they were made, to find where a game against DOS C&C starts to differ.
*/
extern bool DosRandTrace;

/* How many draws since the last DOS_Srand. */
int DOS_Rand_Count(void);

/* Moves rand() n draws forward, or back for a negative n (for the sync test). */
void DOS_Rand_Step(int n);

/* The simulation's table of 256 bytes (RAND.CPP), for Sim_Random_Pick. */
extern int SimRandIndex;
int Sim_Random(void);
int Sim_IRandom(int minval, int maxval);

#endif
