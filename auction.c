/*
 * auction.c - SDO Warriors cricket auction
 *
 * Author: Tanushree Jain (tjain@constructor.university)
 * Software Development and Operation, Constructor University, Fall 2026
 *
 * Usage:   ./auction <seed> [moves]
 * Example: ./auction 7 "2.5,4,P/P/3,P"
 *
 * The program replays the whole auction from the start every time it is
 * called. The seed decides how the two computer teams behave, and the moves
 * are the bids of SDO Warriors, round by round:
 *   rounds are separated by /
 *   bids inside a round by ,   (amounts in crore, steps of 0.5)
 *   P means "no more bids", the countdown ran out
 * When the moves run out in the middle of a round, the program stops and
 * prints WAITING, so the website knows it is the player's turn.
 *
 * Exit codes: 0 ok, 1 wrong arguments, 2 invalid bid, 3 problem with players.csv
 *
 * Compile: gcc -Wall -Wextra -o auction auction.c -lm
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_PLAYERS  20
#define NUM_TEAMS    3
#define MAX_SQUAD    4
#define BUDGET       3500   /* every team starts with 35 crore            */
#define STEP         50     /* smallest raise is 0.5 crore                */
#define RESERVE      200    /* keep 2 crore for every other empty slot    */
#define MAX_ROUNDS   40
#define USER         0      /* SDO Warriors is always team 0               */

/*
 * All money is stored in lakh as whole numbers (1 crore = 100 lakh),
    * to avoid rounding errors with floating point numbers.
 */

typedef struct {
    int  id;
    char name[40];
    char country[30];
    char role[5];          /* WK, BAT, AR or BOWL */
    char bat_style[30];
    char bowl_style[40];
    int  batting;          /* game ratings 0-100, not real statistics */
    int  bowling;
    int  fielding;
    int  base;             /* base price in lakh */
} Player;

typedef struct {
    const char *name;
    double style;          /* above 1 = pays more, below 1 = careful        */
    const char *favourite; /* role this team likes to pay extra for          */
    int budget;
    int squad[MAX_SQUAD];  /* indexes into the players array                 */
    int size;
} Team;

/* What a computer team thinks during one round */
typedef struct {
    int limit;             /* the most it is willing to pay for this player */
    int folded;            /* 1 = it has dropped out of this round           */
    int stretched;         /* 1 = it already went over its limit once        */
} Plan;

Player players[MAX_PLAYERS];
int    num_players = 0;
int    sold[MAX_PLAYERS];            /* 1 = sold, 0 = not (yet) */

Team teams[NUM_TEAMS] = {
    {"SDO Warriors",      1.00, "",     BUDGET, {0}, 0},
    {"Australia Thunder", 1.15, "BOWL", BUDGET, {0}, 0},
    {"England Royals",    1.00, "BAT",  BUDGET, {0}, 0}
};


/* ---------- random numbers ---------- */

/*
 * Our own small random generator instead of rand(), because rand() gives
 * different numbers on Windows and Linux, and then the tests would pass on
 * one computer and fail on the other. Same seed = same numbers everywhere.
 */
unsigned int rng_state = 1;

void rng_seed(unsigned int seed)
{
    rng_state = seed;
}

double rng_next(void)      /* a number from 0 up to (not including) 1 */
{
    rng_state = rng_state * 1103515245u + 12345u;
    return ((rng_state >> 16) & 0x7fff) / 32768.0;
}

double rng_between(double low, double high)
{
    return low + (high - low) * rng_next();
}


/* ---------- reading players.csv ---------- */

int load_players(const char *path)
{
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return -1;

    char line[256];
    fgets(line, sizeof line, f);          /* skip the header line */

    int n = 0;
    while (fgets(line, sizeof line, f) != NULL && n < MAX_PLAYERS) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0')
            continue;

        Player *p = &players[n];
        double base_cr;
        int got = sscanf(line, "%d,%39[^,],%29[^,],%4[^,],%29[^,],%39[^,],%d,%d,%d,%lf",
                         &p->id, p->name, p->country, p->role, p->bat_style,
                         p->bowl_style, &p->batting, &p->bowling, &p->fielding, &base_cr);
        if (got != 10 || base_cr <= 0) {
            fclose(f);
            return -2;
        }
        p->base = (int)(base_cr * 100 + 0.5);
        n++;
    }
    fclose(f);
    return n;
}


/* ---------- player and team calculations ---------- */

/* One number for how good a player is, weighted by what his job is */
double overall_rating(const Player *p)
{
    if (strcmp(p->role, "WK") == 0)
        return 0.6 * p->batting + 0.4 * p->fielding;
    if (strcmp(p->role, "BAT") == 0)
        return 0.8 * p->batting + 0.2 * p->fielding;
    if (strcmp(p->role, "BOWL") == 0)
        return 0.8 * p->bowling + 0.2 * p->fielding;

    /* all-rounder: his better skill counts most */
    int best  = p->batting > p->bowling ? p->batting : p->bowling;
    int other = p->batting > p->bowling ? p->bowling : p->batting;
    return 0.6 * best + 0.3 * other + 0.1 * p->fielding;
}

/* What a player is worth in lakh: base price + 0.45 crore per rating point above 60 */
int player_value(const Player *p)
{
    return p->base + (int)((overall_rating(p) - 60) * 45);
}

int has_role(const Team *t, const char *role)
{
    for (int i = 0; i < t->size; i++)
        if (strcmp(players[t->squad[i]].role, role) == 0)
            return 1;
    return 0;
}

int missing_roles(const Team *t)
{
    const char *roles[] = {"WK", "BAT", "AR", "BOWL"};
    int missing = 0;
    for (int r = 0; r < 4; r++)
        if (!has_role(t, roles[r]))
            missing++;
    return missing;
}

/* The most a team can bid and still afford 2 crore for each other empty slot */
int can_afford(const Team *t)
{
    int other_slots = MAX_SQUAD - t->size - 1;
    if (other_slots < 0)
        return 0;
    return t->budget - RESERVE * other_slots;
}

int round_down(double lakh)      /* to a multiple of 0.5 crore */
{
    return ((int)lakh / STEP) * STEP;
}


/* ---------- how the computer teams bid ---------- */

/*
 * The limit is decided once, when the player comes up:
 *   value x need x style x favourite role x a random mood (0.85 - 1.15)
 * and never more than the team can afford.
 */
int ai_limit(const Team *t, const Player *p)
{
    double need;
    int free_slots = MAX_SQUAD - t->size;
    if (free_slots == 0)
        need = 0;
    else if (!has_role(t, p->role))
        need = 1;
    else if (free_slots > missing_roles(t))
        need = 0.45;          /* a second player in the same role is worth less */
    else
        need = 0;             /* keep the slots for the roles still missing */

    double favourite = strcmp(t->favourite, p->role) == 0 ? 1.1 : 1.0;
    double mood = rng_between(0.85, 1.15);

    int limit = round_down(player_value(p) * need * t->style * favourite * mood);
    if (limit > can_afford(t))
        limit = round_down(can_afford(t));
    if (limit < p->base)
        limit = 0;            /* not interested at all */
    return limit;
}

/* Does this computer team want to bid right now? Returns 1 if yes. */
int ai_wants_to_bid(int t, Plan *plan, int price, int leader, const Player *p)
{
    if (t == leader || plan->folded || plan->limit == 0)
        return 0;

    int min_bid = leader < 0 ? p->base : price + STEP;

    /* sometimes a team gets carried away when SDO Warriors is winning */
    if (min_bid > plan->limit && leader == USER && !plan->stretched && rng_next() < 0.15) {
        plan->stretched = 1;
        plan->limit = round_down(plan->limit * 1.1);
        if (plan->limit > can_afford(&teams[t]))
            plan->limit = round_down(can_afford(&teams[t]));
    }

    if (min_bid > plan->limit) {
        plan->folded = 1;
        return 0;
    }

    /* close to its limit a team can lose its nerve and drop out early */
    if (leader >= 0 && price >= 0.8 * plan->limit && rng_next() < 0.25) {
        plan->folded = 1;
        return 0;
    }
    return 1;
}

/* How much the team bids: usually small raises, sometimes a big jump */
int ai_bid_amount(int t, const Plan *plan, int price, int leader, const Player *p)
{
    double r = rng_next();
    int bid;

    if (leader < 0) {
        /* opening bid: mostly the base price, sometimes a bit more */
        bid = p->base;
        if (r > 0.8)
            bid += STEP * (1 + (int)(rng_next() * 2));
    } else {
        int aggressive = teams[t].style > 1.05;
        double small  = aggressive ? 0.45 : 0.60;
        double medium = aggressive ? 0.75 : 0.88;
        double large  = aggressive ? 0.92 : 0.97;

        if (r < small)
            bid = price + STEP;
        else if (r < medium)
            bid = price + 2 * STEP;
        else if (r < large)
            bid = price + (3 + (int)(rng_next() * 2)) * STEP;
        else    /* power bid: jump a big part of the way to the limit */
            bid = round_down(price + (plan->limit - price) * rng_between(0.4, 0.7));

        if (bid < price + STEP)
            bid = price + STEP;
    }

    if (bid > plan->limit)
        bid = plan->limit;
    return bid;
}


/* ---------- one round of the auction ---------- */

void buy(int t, int player_index, int price)
{
    Team *team = &teams[t];
    team->squad[team->size++] = player_index;
    team->budget -= price;
    sold[player_index] = 1;
}

/* Turns "4.5" into 450 lakh. Returns -1 if it is not a valid amount. */
int parse_bid(const char *text)
{
    char *end;
    double crore = strtod(text, &end);
    if (end == text || *end != '\0' || crore <= 0)
        return -1;
    int lakh = (int)(crore * 100 + 0.5);
    if (lakh % STEP != 0)
        return -1;
    return lakh;
}

/*
 * Plays one round. moves is the text of this round, e.g. "2.5,4,P",
 * or NULL if SDO Warriors has not done anything in this round yet.
 * Returns 0 when the round is over, 1 when it waits for SDO Warriors,
 * 2 when SDO Warriors made an invalid bid.
 */
int play_round(int round_no, int pi, char *moves)
{
    Player *p = &players[pi];
    Plan plans[NUM_TEAMS] = {{0}};
    int price = p->base;
    int leader = -1;

    for (int t = 1; t < NUM_TEAMS; t++)
        plans[t].limit = ai_limit(&teams[t], p);

    printf("ROUND %d %d %.2f\n", round_no, p->id, p->base / 100.0);

    char *move = moves ? strtok(moves, ",") : NULL;

    while (1) {
        /* first the computer teams: the keenest one bids */
        int bidder = -1;
        double keenest = -1;
        for (int t = 1; t < NUM_TEAMS; t++) {
            if (ai_wants_to_bid(t, &plans[t], price, leader, p)) {
                double keenness = rng_next();
                if (keenness > keenest) {
                    keenest = keenness;
                    bidder = t;
                }
            }
        }
        if (bidder > 0) {
            price = ai_bid_amount(bidder, &plans[bidder], price, leader, p);
            leader = bidder;
            int delay = 600 + (int)(rng_next() * 1800);   /* thinking time for the website */
            printf("BID %d %.2f %d\n", bidder, price / 100.0, delay);
            continue;
        }

        /* nobody else wants to bid: it is SDO Warriors' turn */
        if (move == NULL) {
            printf("WAITING %d %d %.2f %d\n", round_no, p->id, price / 100.0, leader);
            return 1;
        }
        if (strcmp(move, "P") == 0 || strcmp(move, "p") == 0)
            break;

        int bid = parse_bid(move);
        int min_bid = leader < 0 ? p->base : price + STEP;
        Team *me = &teams[USER];

        if (bid < 0) {
            fprintf(stderr, "Error: '%s' is not a valid bid (use steps of 0.5 crore)\n", move);
            return 2;
        }
        if (leader == USER) {
            fprintf(stderr, "Error: SDO Warriors is already the highest bidder\n");
            return 2;
        }
        if (me->size >= MAX_SQUAD) {
            fprintf(stderr, "Error: SDO Warriors already has %d players\n", MAX_SQUAD);
            return 2;
        }
        if (bid < min_bid) {
            fprintf(stderr, "Error: bid %.2f is too low, the minimum is %.2f\n",
                    bid / 100.0, min_bid / 100.0);
            return 2;
        }
        if (bid > can_afford(me)) {
            fprintf(stderr, "Error: bid %.2f is more than SDO Warriors can afford (%.2f)\n",
                    bid / 100.0, can_afford(me) / 100.0);
            return 2;
        }

        price = bid;
        leader = USER;
        printf("BID %d %.2f 0\n", USER, price / 100.0);
        move = strtok(NULL, ",");
    }

    if (leader < 0) {
        printf("UNSOLD %d\n", p->id);
    } else {
        buy(leader, pi, price);
        printf("SOLD %d %d %.2f\n", p->id, leader, price / 100.0);
    }
    return 0;
}


/* ---------- the season after the auction ---------- */

/* Average rating of the squad, minus 8 for every role the team is missing */
double team_rating(const Team *t)
{
    if (t->size == 0)
        return 40;

    double sum = 0;
    for (int i = 0; i < t->size; i++)
        sum += overall_rating(&players[t->squad[i]]);

    return sum / t->size - 8 * missing_roles(t);
}

void play_season(void)
{
    double rating[NUM_TEAMS];
    int wins[NUM_TEAMS] = {0};

    for (int t = 0; t < NUM_TEAMS; t++)
        rating[t] = team_rating(&teams[t]);

    /* every team plays every other team twice */
    for (int leg = 0; leg < 2; leg++) {
        for (int a = 0; a < NUM_TEAMS; a++) {
            for (int b = a + 1; b < NUM_TEAMS; b++) {
                double chance_a = 1.0 / (1.0 + pow(10, (rating[b] - rating[a]) / 10.0));
                int winner = rng_next() < chance_a ? a : b;
                wins[winner]++;
                double chance = winner == a ? chance_a : 1 - chance_a;
                printf("MATCH %d %d %d %d\n", a, b, winner, (int)(chance * 100 + 0.5));
            }
        }
    }

    /* league table: most wins first, team rating breaks a tie */
    int order[NUM_TEAMS];
    for (int t = 0; t < NUM_TEAMS; t++)
        order[t] = t;
    for (int i = 0; i < NUM_TEAMS - 1; i++) {
        for (int j = i + 1; j < NUM_TEAMS; j++) {
            int x = order[i], y = order[j];
            if (wins[y] > wins[x] || (wins[y] == wins[x] && rating[y] > rating[x])) {
                order[i] = y;
                order[j] = x;
            }
        }
    }

    for (int i = 0; i < NUM_TEAMS; i++) {
        int t = order[i];
        printf("TABLE %d %d %d %d %.1f\n", i + 1, t, wins[t], wins[t] * 2, rating[t]);
    }
    printf("CHAMPION %d %s\n", order[0], teams[order[0]].name);
}


/* ---------- main ---------- */

void print_teams(void)
{
    for (int t = 0; t < NUM_TEAMS; t++) {
        printf("TEAM %d %.2f %d", t, teams[t].budget / 100.0, teams[t].size);
        for (int i = 0; i < teams[t].size; i++)
            printf(" %d", players[teams[t].squad[i]].id);
        printf("\n");
    }
}

int main(int argc, char *argv[])
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Usage: %s <seed> [moves]\n", argv[0]);
        fprintf(stderr, "Example: %s 7 \"2.5,4,P/P/3,P\"\n", argv[0]);
        return 1;
    }

    char *end;
    unsigned long seed = strtoul(argv[1], &end, 10);
    if (end == argv[1] || *end != '\0' || argv[1][0] == '-') {
        fprintf(stderr, "Error: seed must be a whole number of 0 or more\n");
        return 1;
    }
    rng_seed((unsigned int)seed);

    const char *path = getenv("AUCTION_DATA");
    if (path == NULL)
        path = "players.csv";
    num_players = load_players(path);
    if (num_players == -1) {
        fprintf(stderr, "Error: cannot open %s\n", path);
        return 3;
    }
    if (num_players <= 0) {
        fprintf(stderr, "Error: %s has a broken line\n", path);
        return 3;
    }

    /* cut the moves into rounds at every / */
    static char buffer[2048];
    char *rounds[MAX_ROUNDS];
    int num_rounds = 0;
    if (argc == 3) {
        if (strlen(argv[2]) >= sizeof buffer) {
            fprintf(stderr, "Error: too many moves\n");
            return 1;
        }
        strcpy(buffer, argv[2]);
        char *start = buffer;
        while (num_rounds < MAX_ROUNDS) {
            rounds[num_rounds++] = start;
            char *slash = strchr(start, '/');
            if (slash == NULL)
                break;
            *slash = '\0';
            start = slash + 1;
        }
    }

    for (int t = 0; t < NUM_TEAMS; t++)
        printf("TEAMNAME %d %s\n", t, teams[t].name);

    /* every player once, then one more chance for the unsold ones */
    int queue[2 * MAX_PLAYERS];
    int queue_len = 0;
    for (int i = 0; i < num_players; i++)
        queue[queue_len++] = i;

    int round_no = 0;
    for (int q = 0; q < queue_len; q++) {
        int pi = queue[q];
        char *moves = round_no < num_rounds && rounds[round_no][0] != '\0' ? rounds[round_no] : NULL;
        round_no++;

        int result = play_round(round_no, pi, moves);
        if (result == 2)
            return 2;
        if (result == 1) {
            print_teams();
            return 0;
        }

        /* after the last player, the unsold ones come back once */
        if (q == num_players - 1) {
            for (int i = 0; i < num_players; i++)
                if (!sold[i])
                    queue[queue_len++] = i;
            if (queue_len > num_players)
                printf("ACCELERATED %d\n", queue_len - num_players);
        }
    }

    print_teams();
    play_season();
    return 0;
}
