#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAXPLAYERS 20
#define MAXROUNDS  40
#define MAXMOVES   60
#define TEAMS      3
#define BUDGET     35000    /* 35 million euros */
#define STEP       500      /* computer teams raise by at least 0.5 million */
#define USER       0        /* SDO Warriors is always team 0 */

/*
  Money is kept in thousands of euros as whole numbers (35000 = 35 million),
  so we never compare doubles like 4.3 and 4.2999999.
 */

/* the players, read from players.csv */
int  playerCount = 0;
int  playerId[MAXPLAYERS];
char playerName[MAXPLAYERS][40];
char playerCountry[MAXPLAYERS][30];
char playerRole[MAXPLAYERS][5];          /* WK, BAT, AR or BOWL */
char batStyle[MAXPLAYERS][30];
char bowlStyle[MAXPLAYERS][40];
int  batting[MAXPLAYERS];
int  bowling[MAXPLAYERS];
int  fielding[MAXPLAYERS];
int  basePrice[MAXPLAYERS];
int  soldTo[MAXPLAYERS];                 /* team number, or -1 if not sold */
int  soldFor[MAXPLAYERS];

/* the teams */
char   teamName[TEAMS][30]  = {"SDO Warriors", "Australia Thunder", "England Royals"};
double teamStyle[TEAMS]     = {1.00, 1.15, 1.00};   /* above 1 = pays more */
char   favourite[TEAMS][5]  = {"", "BOWL", "BAT"};  /* role they pay a bit extra for */
int    money[TEAMS]         = {BUDGET, BUDGET, BUDGET};
int    squadSize[TEAMS]     = {0, 0, 0};

/* what the computer teams think during one round */
int limit[TEAMS];        /* the most a team will pay for this player */
int folded[TEAMS];       /* 1 = dropped out of this round */
int stretched[TEAMS];    /* 1 = already went over its limit once */

/* the moves of SDO Warriors, cut into rounds */
char moves[MAXROUNDS][MAXMOVES][12];
int  moveCount[MAXROUNDS];
int  roundCount = 0;

char roles[4][5] = {"WK", "BAT", "AR", "BOWL"};

int terminal = 0;        /* 1 = the game is played by typing in the terminal */


/* a random number between low and high */
double randomNumber(double low, double high)
{
    return low + (high - low) * (rand() / (double)RAND_MAX);
}


/* reading players.csv */

int splitLine(char line[], char parts[][50])
{
    int count = 0, length = 0;

    for (int i = 0; line[i] != '\0'; i++) {
        if (line[i] == ',') {
            parts[count][length] = '\0';
            count++;
            length = 0;
            if (count >= 10)
                return 0;            
        } else if (line[i] != '\n' && line[i] != '\r' && length < 49) {
            parts[count][length] = line[i];
            length++;
        }
    }
    parts[count][length] = '\0';
    return count + 1;
}

int loadPlayers(char fileName[])
{
    FILE *file = fopen(fileName, "r");
    if (file == NULL)
        return -1;

    char line[300];
    char parts[10][50];

    fgets(line, 300, file);      /* the first line only has the column names */

    while (fgets(line, 300, file) != NULL && playerCount < MAXPLAYERS) {
        if (line[0] == '\n' || line[0] == '\r')
            continue;

        if (splitLine(line, parts) != 10) {
            fclose(file);
            return -2;
        }

        int p = playerCount;
        playerId[p] = atoi(parts[0]);
        strcpy(playerName[p], parts[1]);
        strcpy(playerCountry[p], parts[2]);
        strcpy(playerRole[p], parts[3]);
        strcpy(batStyle[p], parts[4]);
        strcpy(bowlStyle[p], parts[5]);
        batting[p]   = atoi(parts[6]);
        bowling[p]   = atoi(parts[7]);
        fielding[p]  = atoi(parts[8]);
        basePrice[p] = (int)(atof(parts[9]) * 1000 + 0.5);
        soldTo[p] = -1;

        if (basePrice[p] <= 0) {
            fclose(file);
            return -2;
        }
        playerCount++;
    }

    fclose(file);
    return playerCount;
}


/* what a player is worth */

/* one rating for the player, based on what his job in the team is */
double playerRating(int p)
{
    if (strcmp(playerRole[p], "WK") == 0)
        return 0.6 * batting[p] + 0.4 * fielding[p];
    if (strcmp(playerRole[p], "BAT") == 0)
        return 0.8 * batting[p] + 0.2 * fielding[p];
    if (strcmp(playerRole[p], "BOWL") == 0)
        return 0.8 * bowling[p] + 0.2 * fielding[p];

    /* all-rounder: his better skill counts most */
    if (batting[p] > bowling[p])
        return 0.6 * batting[p] + 0.3 * bowling[p] + 0.1 * fielding[p];
    return 0.6 * bowling[p] + 0.3 * batting[p] + 0.1 * fielding[p];
}

/* base price + 0.45 million for every rating point above 60 */
int playerValue(int p)
{
    return basePrice[p] + (int)((playerRating(p) - 60) * 450);
}

int hasRole(int team, char role[])
{
    for (int p = 0; p < playerCount; p++)
        if (soldTo[p] == team && strcmp(playerRole[p], role) == 0)
            return 1;
    return 0;
}

/* round an amount down to a multiple of 0.1 million */
int roundDown(double amount)
{
    return ((int)amount / 100) * 100;
}


/*  how the computer teams bid  */

/* The limit is decided once, when the player comes up:
   value x team style x favourite role x a random mood between 0.85 and 1.15 */
int computerLimit(int team, int p)
{
    if (hasRole(team, playerRole[p]))
        return 0;                    /* only one player per role */

    double extra = 1.0;
    if (strcmp(favourite[team], playerRole[p]) == 0)
        extra = 1.1;
    double mood = randomNumber(0.85, 1.15);

    int most = roundDown(playerValue(p) * teamStyle[team] * extra * mood);
    if (most > money[team])
        most = money[team];
    if (most < basePrice[p])
        most = 0;                    /* not interested at all */
    return most;
}

/* Does this computer team want to bid right now? */
int wantsToBid(int team, int p, int price, int leader)
{
    if (team == leader || folded[team] || limit[team] == 0)
        return 0;

    int lowest = price + STEP;
    if (leader < 0)
        lowest = basePrice[p];

    /* sometimes a team gets carried away when SDO Warriors is winning */
    if (lowest > limit[team] && leader == USER && !stretched[team] && randomNumber(0, 1) < 0.15) {
        stretched[team] = 1;
        limit[team] = roundDown(limit[team] * 1.1);
        if (limit[team] > money[team])
            limit[team] = money[team];
    }

    if (lowest > limit[team]) {
        folded[team] = 1;
        return 0;
    }

    /* close to its limit a team can lose its patience and drop out early */
    if (leader >= 0 && price >= 0.8 * limit[team] && randomNumber(0, 1) < 0.25) {
        folded[team] = 1;
        return 0;
    }
    return 1;
}

/* How much the team bids: usually a small raise, sometimes a big jump */
int computerBid(int team, int p, int price, int leader)
{
    double luck = randomNumber(0, 1);
    int bid;

    if (leader < 0) {
        bid = basePrice[p];                       /* opening bid */
        if (luck > 0.8)
            bid = bid + STEP * (1 + rand() % 2);
    } else if (teamStyle[team] > 1.05) {          /* aggressive team: bigger jumps */
        if (luck < 0.45)
            bid = price + STEP;
        else if (luck < 0.75)
            bid = price + 2 * STEP;
        else if (luck < 0.92)
            bid = price + (3 + rand() % 2) * STEP;
        else
            bid = roundDown(price + (limit[team] - price) * randomNumber(0.4, 0.7));
    } else {                                      /* careful team: small steps */
        if (luck < 0.60)
            bid = price + STEP;
        else if (luck < 0.88)
            bid = price + 2 * STEP;
        else if (luck < 0.97)
            bid = price + (3 + rand() % 2) * STEP;
        else
            bid = roundDown(price + (limit[team] - price) * randomNumber(0.4, 0.7));
    }

    if (leader >= 0 && bid < price + STEP)
        bid = price + STEP;
    if (bid > limit[team])
        bid = limit[team];
    return bid;
}


/* the bids of SDO Warriors  */

/* "4.3" -> 4300. Returns -1 if it is not a number with at most one decimal. */
int readBid(char text[])
{
    int dots = 0, decimals = 0;

    if (text[0] == '\0')
        return -1;
    for (int i = 0; text[i] != '\0'; i++) {
        if (text[i] == '.') {
            dots++;
        } else if (text[i] >= '0' && text[i] <= '9') {
            if (dots == 1)
                decimals++;
        } else {
            return -1;
        }
    }
    if (dots > 1 || decimals > 1)
        return -1;

    return (int)(atof(text) * 1000 + 0.5);
}

/* Checks a bid. Prints the reason and returns 0 if it is not allowed. */
int bidAllowed(int bid, int price, int leader, int p, char text[])
{
    int lowest = price + 100;            /* SDO Warriors may raise by any amount */
    if (leader < 0)
        lowest = basePrice[p];

    if (bid < 0) {
        fprintf(stderr, "Error: '%s' is not a valid bid\n", text);
        return 0;
    }
    if (leader == USER) {
        fprintf(stderr, "Error: SDO Warriors is already the highest bidder\n");
        return 0;
    }
    if (hasRole(USER, playerRole[p])) {
        fprintf(stderr, "Error: SDO Warriors already has a player for %s\n", playerRole[p]);
        return 0;
    }
    if (bid < lowest) {
        fprintf(stderr, "Error: the bid must be at least %.2f million\n", lowest / 1000.0);
        return 0;
    }
    if (bid > money[USER]) {
        fprintf(stderr, "Error: SDO Warriors only has %.2f million left\n", money[USER] / 1000.0);
        return 0;
    }
    return 1;
}


/* playing in the terminal */

/* waits a few seconds, so the bids in the terminal do not all appear at once */
void waitSeconds(int seconds)
{
    time_t start = time(NULL);
    while (time(NULL) - start < seconds) {
        /* just wait */
    }
}

char *roleName(char role[])
{
    if (strcmp(role, "WK") == 0)
        return "wicketkeeper";
    if (strcmp(role, "BAT") == 0)
        return "batter";
    if (strcmp(role, "AR") == 0)
        return "all-rounder";
    return "bowler";
}

void showPlayer(int p, int roundNumber)
{
    printf("\n--------------------------------------------------\n");
    if (roundNumber <= playerCount)
        printf("PLAYER %d of %d\n", roundNumber, playerCount);
    else
        printf("UNSOLD ROUND\n");
    printf("--------------------------------------------------\n");
    printf("Name:           %s\n", playerName[p]);
    printf("Country:        %s\n", playerCountry[p]);
    printf("Role:           %s\n", roleName(playerRole[p]));
    printf("Batting style:  %s\n", batStyle[p]);
    printf("Bowling style:  %s\n", bowlStyle[p]);
    printf("Ratings:        Batting %d | Bowling %d | Fielding %d\n", batting[p], bowling[p], fielding[p]);
    printf("Base price:     %.2f million euros\n", basePrice[p] / 1000.0);
    printf("\nYour money: %.2f million euros\n", money[USER] / 1000.0);
}

/* reads one line from the keyboard. Returns 0 if there is no more input. */
int readLine(char line[], int size)
{
    if (fgets(line, size, stdin) == NULL)
        return 0;
    for (int i = 0; line[i] != '\0'; i++)
        if (line[i] == '\n' || line[i] == '\r')
            line[i] = '\0';
    return 1;
}

/*
 Asks SDO Warriors what to do:
 a bid like "4.5", "W" (wait for the next bid) or "P" (out of this player).
 Returns 0 if the player typed exit.
 */
int askUser(char move[], int p, int price, int leader, int nextTeam)
{
    int lowest = price + 100;
    if (leader < 0)
        lowest = basePrice[p];

    int canBid = leader != USER && !hasRole(USER, playerRole[p]) && money[USER] >= lowest;

    /* SDO Warriors cannot bid right now: the round just goes on */
    if (!canBid) {
        if (nextTeam >= 0) {
            strcpy(move, "W");
            waitSeconds(2);
        } else {
            strcpy(move, "P");
        }
        return 1;
    }

    char line[50];
    while (1) {
        printf("Your move - type an amount, press Enter to wait, s to skip, or exit: ");
        if (!readLine(line, 50) || strcmp(line, "exit") == 0)
            return 0;

        if (line[0] == '\0') {               /* Enter: let the others go on */
            if (nextTeam >= 0) {
                strcpy(move, "W");
                waitSeconds(2);
            } else {
                strcpy(move, "P");
            }
            return 1;
        }
        if (strcmp(line, "s") == 0 || strcmp(line, "S") == 0) {
            strcpy(move, "P");
            return 1;
        }
        if (bidAllowed(readBid(line), price, leader, p, line)) {
            strcpy(move, line);
            return 1;
        }
    }
}

void showBid(int team, int price, int thinkTime)
{
    if (terminal) {
        printf("\n[%s] bids %.2f million\n", teamName[team], price / 1000.0);
        printf("Current bid: %.2f million (%s)\n", price / 1000.0, teamName[team]);
    } else {
        printf("BID %d %.2f %d\n", team, price / 1000.0, thinkTime);
    }
}


/*  one round  */

/*
  Plays the auction for one player.
  Returns 0 when the round is over, 1 when it has to wait for SDO Warriors,
  2 when SDO Warriors made an invalid move, 3 when the player typed exit.
 */
int playRound(int roundNumber, int p, int r)
{
    int price = basePrice[p];
    int leader = -1;          /* who has the highest bid, -1 = nobody yet */
    int userOut = 0;
    int next = 0;             /* which move of this round we read next */

    for (int t = 1; t < TEAMS; t++) {
        limit[t] = computerLimit(t, p);
        folded[t] = 0;
        stretched[t] = 0;
    }

    if (terminal) {
        if (hasRole(USER, playerRole[p]))
            printf("\nYou already have a %s, so you sit this one out.\n", roleName(playerRole[p]));
        else if (money[USER] < basePrice[p])
            printf("\nYou do not have enough money for this player.\n");
        printf("\nBidding starts at %.2f million ...\n", basePrice[p] / 1000.0);
    } else {
        printf("ROUND %d %d %.2f\n", roundNumber, playerId[p], basePrice[p] / 1000.0);
    }

    while (1) {
        /* Every computer team that wants to bid gets a random reaction time.
           The fastest one bids next, and its reaction time is also how long it
           "thinks" on the website before the bid appears. */
        int nextTeam = -1, nextBid = 0, thinkTime = 0;
        double fastest = 2;
        for (int t = 1; t < TEAMS; t++) {
            if (wantsToBid(t, p, price, leader)) {
                double reaction = randomNumber(0, 1);
                if (reaction < fastest) {
                    fastest = reaction;
                    nextTeam = t;
                }
            }
        }
        if (nextTeam > 0) {
            nextBid = computerBid(nextTeam, p, price, leader);
            thinkTime = 600 + (int)(fastest * 1800);
        }

        /* SDO Warriors left this round: the computer teams carry on alone */
        if (userOut) {
            if (nextTeam < 0)
                break;
            if (terminal)
                waitSeconds(2);
            price = nextBid;
            leader = nextTeam;
            showBid(nextTeam, price, thinkTime);
            continue;
        }

        /* get the next move: typed in the terminal, or from the moves text */
        char move[12];
        if (terminal) {
            if (!askUser(move, p, price, leader, nextTeam))
                return 3;
        } else {
            if (r >= roundCount || next >= moveCount[r]) {
                printf("WAITING %d %d %.2f %d %d %.2f %d\n", roundNumber, playerId[p], price / 1000.0,
                       leader, nextTeam, nextBid / 1000.0, thinkTime);
                return 1;
            }
            strcpy(move, moves[r][next]);
            next++;
        }

        if (strcmp(move, "W") == 0) {
            if (nextTeam < 0) {
                fprintf(stderr, "Error: nobody is about to bid, so there is nothing to wait for\n");
                return 2;
            }
            price = nextBid;
            leader = nextTeam;
            showBid(nextTeam, price, thinkTime);
        } else if (strcmp(move, "P") == 0) {
            userOut = 1;
        } else {
            int bid = readBid(move);
            if (!bidAllowed(bid, price, leader, p, move))
                return 2;
            price = bid;
            leader = USER;
            showBid(USER, price, 0);
        }
    }

    if (leader < 0) {
        if (terminal)
            printf("\nNobody bid. %s is unsold.\n", playerName[p]);
        else
            printf("UNSOLD %d\n", playerId[p]);
    } else {
        soldTo[p] = leader;
        soldFor[p] = price;
        money[leader] = money[leader] - price;
        squadSize[leader]++;
        if (terminal) {
            printf("\nGoing once... going twice...\n");
            printf("SOLD! %s goes to %s for %.2f million\n", playerName[p], teamName[leader], price / 1000.0);
            printf("Your money: %.2f million\n", money[USER] / 1000.0);
        } else {
            printf("SOLD %d %d %.2f\n", playerId[p], leader, price / 1000.0);
        }
    }
    return 0;
}


/*  after the auction */

void printTeams(void)
{
    for (int t = 0; t < TEAMS; t++) {
        printf("TEAM %d %.2f %d", t, money[t] / 1000.0, squadSize[t]);
        for (int p = 0; p < playerCount; p++)
            if (soldTo[p] == t)
                printf(" %d", playerId[p]);
        printf("\n");
    }
}

/* 2 points for every role the team has: WK, BAT, AR and BOWL */
int teamPoints(int team)
{
    int points = 0;
    for (int i = 0; i < 4; i++)
        if (hasRole(team, roles[i]))
            points = points + 2;
    return points;
}

/* sorts the teams: most points first, then more money left */
void rankTeams(int order[])
{
    for (int t = 0; t < TEAMS; t++)
        order[t] = t;
    for (int i = 0; i < TEAMS - 1; i++) {
        for (int j = i + 1; j < TEAMS; j++) {
            int a = order[i], b = order[j];
            if (teamPoints(b) > teamPoints(a) ||
                (teamPoints(b) == teamPoints(a) && money[b] > money[a])) {
                order[i] = b;
                order[j] = a;
            }
        }
    }
}

/* the result for the website and the tests */
void printResult(void)
{
    for (int p = 0; p < playerCount; p++)
        if (soldTo[p] >= 0)
            printf("BOUGHT %d %d %.2f\n", soldTo[p], playerId[p], soldFor[p] / 1000.0);

    int order[TEAMS];
    rankTeams(order);
    for (int i = 0; i < TEAMS; i++) {
        int t = order[i];
        printf("RESULT %d %d %d %d %.2f %.2f\n", i + 1, t, squadSize[t], teamPoints(t),
               (BUDGET - money[t]) / 1000.0, money[t] / 1000.0);
    }
    printf("WINNER %d %s\n", order[0], teamName[order[0]]);
}

/* the result in the terminal, as a table people can read.
   finished = 0 means the player typed exit before the end. */
void showResult(int finished)
{
    int order[TEAMS];
    rankTeams(order);

    printf("\n==================================================\n");
    if (finished)
        printf("            AUCTION 2026 - FINAL RESULT\n");
    else
        printf("      You left the auction - result so far\n");
    printf("==================================================\n");
    printf("%-4s %-19s %-8s %-9s %-9s %s\n", "Pos", "Team", "Players", "Spent", "Left", "Points");
    for (int i = 0; i < TEAMS; i++) {
        int t = order[i];
        printf("%-4d %-19s %-8d %-9.2f %-9.2f %d\n", i + 1, teamName[t], squadSize[t],
               (BUDGET - money[t]) / 1000.0, money[t] / 1000.0, teamPoints(t));
    }
    printf("(money in million euros)\n\n");

    for (int i = 0; i < TEAMS; i++) {
        int t = order[i];
        printf("%s:\n", teamName[t]);
        if (squadSize[t] == 0)
            printf("   no players\n");
        for (int p = 0; p < playerCount; p++)
            if (soldTo[p] == t)
                printf("   %-20s %-5s %.2f million\n", playerName[p], playerRole[p], soldFor[p] / 1000.0);
    }

    printf("\nPoints: 2 for each role in the squad (8 maximum).\n");
    printf("Same points: more money left ranks higher.\n");
    if (finished)
        printf("\nWINNER: %s!\n", teamName[order[0]]);
}

/* the welcome text of the terminal game. Returns 0 if the player typed exit. */
int welcome(void)
{
    int count[4] = {0, 0, 0, 0};
    for (int p = 0; p < playerCount; p++)
        for (int i = 0; i < 4; i++)
            if (strcmp(playerRole[p], roles[i]) == 0)
                count[i]++;

    printf("\n==================================================\n");
    printf("              WELCOME TO AUCTION 2026\n");
    printf("==================================================\n");
    printf("AUCTION 2026 is a cricket player auction game.\n");
    printf("You are SDO Warriors. Your opponents are Australia Thunder and England Royals.\n\n");
    printf("Every team has 35 million euros and room for 4 players, one of each role:\n");
    printf("  WK   wicketkeeper - keeps wicket and bats\n");
    printf("  BAT  batter       - scores the runs\n");
    printf("  AR   all-rounder  - bats and bowls\n");
    printf("  BOWL bowler       - takes the wickets\n\n");
    printf("There are %d players in the auction: %d wicketkeepers, %d batters,\n", playerCount, count[0], count[1]);
    printf("%d all-rounders and %d bowlers.\n\n", count[2], count[3]);
    printf("Rules:\n");
    printf(" - Players come up one at a time. Bidding starts at the base price.\n");
    printf(" - Bid any amount higher than the current bid, as long as you have the money.\n");
    printf(" - You can only buy one player per role.\n");
    printf(" - When nobody bids any more, the last bidder buys the player.\n");
    printf(" - Players nobody buys come back once more at the end.\n");
    printf(" - 2 points for each role in your team. Most points wins,\n");
    printf("   with the same points the team with more money left wins.\n");
    printf(" - Type exit at any time to leave the game.\n\n");

    char line[50];
    while (1) {
        printf("Type 1 to start the auction: ");
        if (!readLine(line, 50) || strcmp(line, "exit") == 0)
            return 0;
        if (strcmp(line, "1") == 0)
            return 1;
    }
}

/* asks the player to type 1 before the bidding of a player starts */
int readyForBidding(void)
{
    char line[50];
    while (1) {
        printf("\nType 1 to start the bidding: ");
        if (!readLine(line, 50) || strcmp(line, "exit") == 0)
            return 0;
        if (strcmp(line, "1") == 0)
            return 1;
    }
}


/*  main */

/* Cuts the moves text into rounds (at /) and single moves (at ,) */
int readMoves(char text[])
{
    int length = 0;
    roundCount = 1;
    moveCount[0] = 0;

    for (int i = 0; ; i++) {
        char c = text[i];
        if (c == ',' || c == '/' || c == '\0') {
            if (length > 0) {
                moves[roundCount - 1][moveCount[roundCount - 1]][length] = '\0';
                moveCount[roundCount - 1]++;
                length = 0;
            }
            if (c == '\0')
                break;
            if (c == '/') {
                if (roundCount >= MAXROUNDS)
                    return 0;
                moveCount[roundCount] = 0;
                roundCount++;
            }
        } else {
            if (length >= 11 || moveCount[roundCount - 1] >= MAXMOVES)
                return 0;
            if (c >= 'a' && c <= 'z')
                c = c - 'a' + 'A';           /* w and p work as well */
            moves[roundCount - 1][moveCount[roundCount - 1]][length] = c;
            length++;
        }
    }
    return 1;
}

int main(int argc, char *argv[])
{
    /* no arguments: play the game in the terminal */
    if (argc == 1) {
        terminal = 1;
        srand(time(NULL));          /* a different game every time */
    }

    if (argc > 3) {
        fprintf(stderr, "Usage: %s <seed> [moves]\n", argv[0]);
        fprintf(stderr, "Example: %s 7 \"W,3.5,W,P/P\"\n", argv[0]);
        return 1;
    }

    if (!terminal && argv[1][0] == '\0') {
        fprintf(stderr, "Error: the seed must be a whole number of 0 or more\n");
        return 1;
    }
    if (!terminal) {
        for (int i = 0; argv[1][i] != '\0'; i++) {
            if (argv[1][i] < '0' || argv[1][i] > '9') {
                fprintf(stderr, "Error: the seed must be a whole number of 0 or more\n");
                return 1;
            }
        }
        srand(atoi(argv[1]));
    }

    if (argc == 3 && !readMoves(argv[2])) {
        fprintf(stderr, "Error: too many moves\n");
        return 1;
    }

    int found = loadPlayers("players.csv");
    if (found == -1) {
        fprintf(stderr, "Error: cannot open players.csv\n");
        return 3;
    }
    if (found <= 0) {
        fprintf(stderr, "Error: players.csv has a broken line\n");
        return 3;
    }

    if (terminal) {
        if (!welcome()) {
            printf("\nGoodbye!\n");
            return 0;
        }
    } else {
        for (int t = 0; t < TEAMS; t++)
            printf("TEAMNAME %d %s\n", t, teamName[t]);
    }

    /* every player once, then the unsold ones get one more chance */
    int queue[2 * MAXPLAYERS];
    int queueLength = 0;
    for (int p = 0; p < playerCount; p++) {
        queue[queueLength] = p;
        queueLength++;
    }

    int finished = 1;
    for (int q = 0; q < queueLength; q++) {
        if (terminal) {
            showPlayer(queue[q], q + 1);
            if (!readyForBidding()) {
                finished = 0;
                break;
            }
        }

        int result = playRound(q + 1, queue[q], q);
        if (result == 2)
            return 2;
        if (result == 3) {          /* the player typed exit */
            finished = 0;
            break;
        }
        if (result == 1) {
            printTeams();
            return 0;
        }

        if (q == playerCount - 1) {
            int before = queueLength;
            for (int p = 0; p < playerCount; p++) {
                if (soldTo[p] < 0) {
                    queue[queueLength] = p;
                    queueLength++;
                }
            }
            if (queueLength > before && terminal)
                printf("\nUnsold players come back once more at their base price.\n");
            else if (queueLength > before)
                printf("ACCELERATED %d\n", queueLength - before);
        }
    }

    if (terminal) {
        showResult(finished);
    } else {
        printTeams();
        printResult();
    }
    return 0;
}
