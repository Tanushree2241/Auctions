/*
  test_auction.c - the tests for auction.c, all in one file
  Compile and run (Windows, Mac and Linux):
     gcc -Wall -Wextra -o test_auction test_auction.c
      ./test_auction
 
  Every line starts with PASS, FAIL or SKIP and the type in [ ].
  Some tests need Docker (image auction:1.0) or the website (python server.py).
  When those are not there, the test is skipped. Inside the
  Docker build, only the tests that need are there, nothing else can run.
 
  auction.c has its own main(), and a program can only have one.
  So while we include it (for the unit tests), we rename its main to auctionMain.
 */

/* needed for popen() on Linux and Mac when strict C is used */
#define _POSIX_C_SOURCE 200809L

#define main auctionMain
#include "auction.c"
#undef main

/* Windows and Linux run commands differently */
#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#define PROGRAM "auction_test.exe"
#else
#include <sys/wait.h>
#define PROGRAM "./auction_test"
#endif

/* a whole game where SDO Warriors never bids (P = out of the round) */
#define ALLPASS "P/P/P/P/P/P/P/P/P/P/P/P/P/P/P"

int passed = 0;
int failed = 0;
int skipped = 0;


/*  small helpers  */

void title(char text[])
{
    printf("\n=============== %s ===============\n", text);
}

void heading(char type[], char question[])
{
    printf("\n-- %s: %s\n", type, question);
}

void check(char type[], char name[], int ok)
{
    if (ok) {
        printf("PASS [%s] %s\n", type, name);
        passed++;
    } else {
        printf("FAIL [%s] %s\n", type, name);
        failed++;
    }
    fflush(stdout);        
}

void skip(char type[], char name[], char reason[])
{
    printf("SKIP [%s] %s (%s)\n", type, name, reason);
    skipped++;
    fflush(stdout);
}

/* Runs a command like typed in a terminal. What it prints goes into out,
   and the exit code of the command is returned. */
int run(char command[], char out[], int size)
{
    char full[600];
    snprintf(full, sizeof full, "%s 2>&1", command);    /* 2>&1 = catch the error messages too */

    fflush(stdout);
    FILE *pipe = popen(full, "r");
    if (pipe == NULL) {
        out[0] = '\0';
        return -1;
    }
    int length = fread(out, 1, size - 1, pipe);
    out[length] = '\0';
    int status = pclose(pipe);

#ifdef _WIN32
    return status;
#else
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return -1;             /* the command crashed */
#endif
}

int game(char arguments[], char out[], int size)
{
    char command[400];
    snprintf(command, sizeof command, "%s %s", PROGRAM, arguments);
    return run(command, out, size);
}

/* asks the website for a page, like the browser does. Returns 0 if it answered. */
int website(char path[], char out[], int size)
{
    char command[300];
    snprintf(command, sizeof command, "curl -s -i \"http://localhost:8000%s\"", path);
    return run(command, out, size);
}

/* 1 if the text appears somewhere in the file, 0 if not, -1 if there is no such file */
int fileHas(char fileName[], char text[])
{
    static char content[200000];
    FILE *file = fopen(fileName, "rb");
    if (file == NULL)
        return -1;
    int length = fread(content, 1, sizeof content - 1, file);
    content[length] = '\0';
    fclose(file);
    return strstr(content, text) != NULL;
}

/* writes what a player "types" into a file, so the program can read it as keyboard input */
void writeKeys(char fileName[], char keys[])
{
    FILE *file = fopen(fileName, "w");
    if (file != NULL) {
        fputs(keys, file);
        fclose(file);
    }
}

int dockerReady(void)
{
    char out[300];
    return run("docker image inspect auction:1.0", out, sizeof out) == 0;
}

int websiteReady(void)
{
    char out[300];
    return website("/health", out, sizeof out) == 0 && strstr(out, "ok") != NULL;
}


/*  helpers for the unit tests  */

/* puts every team back to the start: no players, 35 million each */
void resetGame(void)
{
    for (int p = 0; p < playerCount; p++)
        soldTo[p] = -1;
    for (int t = 0; t < TEAMS; t++) {
        money[t] = BUDGET;
        squadSize[t] = 0;
    }
}

/* gives a player to a team */
void giveTo(int team, int p, int price)
{
    soldTo[p] = team;
    soldFor[p] = price;
    money[team] = money[team] - price;
    squadSize[team]++;
}

/* finds a player in players.csv by name */
int findPlayer(char name[])
{
    for (int p = 0; p < playerCount; p++)
        if (strcmp(playerName[p], name) == 0)
            return p;
    return -1;
}


/* SMOKE: the first, quick check on every build. If this fails, nothing else is worth running. */
void testSmoke(int buildCode, char buildOutput[])
{
    heading("SMOKE", "does it build and start at all?");
    char out[2000];
    check("smoke", "auction.c compiles with -Wall -Wextra and no warnings",
          buildCode == 0 && buildOutput[0] == '\0');
    check("smoke", "the program starts with seed 7 and ends with exit code 0",
          game("7", out, sizeof out) == 0);
}

/* SANITY: I changed one thing, does that one thing work?
   My last changes: SDO Warriors may bid any amount (steps of 0.1 million),
   and a team can only buy one player per role. */
void testSanity(void)
{
    heading("SANITY", "does my last change work?");
    char out[3000];
    game("7 2.1", out, sizeof out);
    check("sanity", "an opening bid of 2.1 million (not only 0.5 steps) is accepted",
          strstr(out, "BID 0 2.10 0") != NULL);
    game("7 35,P/1.5", out, sizeof out);
    check("sanity", "after buying a wicketkeeper, a second one is refused",
          strstr(out, "already has a player for WK") != NULL);
}

/* REGRESSION: everything that worked before must still work after every change */
void testRegression(void)
{
    heading("REGRESSION", "did my change break anything that worked before?");
    char out[6000], again[6000], name[150];

    char *arguments[] = {"7", "7 2", "7 p/p", "7 " ALLPASS};
    char *expected[]  = {"ROUND 1 1 2.00", "BID 0 2.00 0", "ROUND 3", "WINNER"};
    for (int i = 0; i < 4; i++) {
        game(arguments[i], out, sizeof out);
        snprintf(name, sizeof name, "'%s' still prints '%s'", arguments[i], expected[i]);
        check("regression", name, strstr(out, expected[i]) != NULL);
    }

    game("7 " ALLPASS, out, sizeof out);
    game("7 " ALLPASS, again, sizeof again);
    check("regression", "the same seed and moves give exactly the same auction", strcmp(out, again) == 0);

#ifdef _WIN32
    skip("regression", "seed 7 is won by England Royals", "rand() works differently on Windows, run it in Docker");
#else
    check("regression", "seed 7 is won by England Royals (the Kubernetes Job checks this too)",
          strstr(out, "WINNER 2 England Royals") != NULL);
#endif
}


/* UNIT: one function on its own, called directly from C */
void testUnit(void)
{
    heading("UNIT", "does one function work on its own?");
    char *u = "unit";

    /* reading players.csv */
    playerCount = 0;
    check(u, "players.csv has 11 players", loadPlayers("players.csv") == 11);
    check(u, "the first player is Jos Buttler, a wicketkeeper",
          strcmp(playerName[0], "Jos Buttler") == 0 && strcmp(playerRole[0], "WK") == 0);
    check(u, "Jos Buttler's base price is 2 million (2000)", basePrice[0] == 2000);
    int count = playerCount;
    playerCount = 0;
    check(u, "a missing file gives -1", loadPlayers("nothere.csv") == -1);
    playerCount = count;

    char line[] = "3,Virat Kohli,India,BAT,Right-hand bat,Right-arm medium,94,25,88,2.00";
    char parts[10][50];
    check(u, "a good csv line has 10 parts", splitLine(line, parts) == 10);
    check(u, "part 2 is the name", strcmp(parts[1], "Virat Kohli") == 0);
    char broken[] = "1,only,four,parts";
    check(u, "a broken line has fewer than 10 parts", splitLine(broken, parts) == 4);

    /* reading a bid */
    check(u, "'4.3' is 4300", readBid("4.3") == 4300);
    check(u, "'10' is 10000", readBid("10") == 10000);
    check(u, "'4.25' is refused (two decimals)", readBid("4.25") == -1);
    check(u, "'abc' is refused", readBid("abc") == -1);
    check(u, "an empty bid is refused", readBid("") == -1);

    /* what a player is worth */
    int kohli = findPlayer("Virat Kohli");
    int rashid = findPlayer("Rashid Khan");
    /* batter: 0.8 x 94 + 0.2 x 88 = 92.8 */
    check(u, "Kohli's rating is 92.8", playerRating(kohli) > 92.79 && playerRating(kohli) < 92.81);
    /* 2000 + (92.8 - 60) x 450 = 16760 */
    check(u, "Kohli's value is 16.76 million", playerValue(kohli) == 16760);
    /* all-rounder, bowling is his better skill: 0.6 x 95 + 0.3 x 62 + 0.1 x 84 = 84 */
    check(u, "Rashid Khan's rating is 84", playerRating(rashid) > 83.99 && playerRating(rashid) < 84.01);
    check(u, "roundDown(4567) is 4500", roundDown(4567) == 4500);

    /* roles and points */
    resetGame();
    giveTo(USER, findPlayer("Jos Buttler"), 5000);
    giveTo(USER, kohli, 12000);
    check(u, "SDO Warriors has a wicketkeeper", hasRole(USER, "WK"));
    check(u, "SDO Warriors has no bowler", !hasRole(USER, "BOWL"));
    check(u, "2 roles give 4 points", teamPoints(USER) == 4);
    check(u, "money left is 35 - 5 - 12 = 18 million", money[USER] == 18000);
    check(u, "a team with no players has 0 points", teamPoints(1) == 0);

    /* which bids are allowed */
    resetGame();
    int buttler = findPlayer("Jos Buttler");
    int rizwan = findPlayer("Mohammad Rizwan");
    printf("      (the lines starting with Error below are expected)\n");
    fflush(stdout);
    check(u, "bidding the base price with no bids yet is allowed", bidAllowed(2000, 2000, -1, buttler, "2"));
    check(u, "bidding below the base price is refused", !bidAllowed(1000, 2000, -1, buttler, "1"));
    check(u, "bidding the same as the current bid is refused", !bidAllowed(3000, 3000, 1, buttler, "3"));
    check(u, "raising by only 0.1 million is allowed", bidAllowed(3100, 3000, 1, buttler, "3.1"));
    check(u, "bidding while already the highest bidder is refused", !bidAllowed(4000, 3000, USER, buttler, "4"));
    check(u, "bidding more money than you have is refused", !bidAllowed(36000, 3000, 1, buttler, "36"));
    giveTo(USER, buttler, 5000);
    check(u, "a second wicketkeeper is refused", !bidAllowed(2000, 1500, -1, rizwan, "2"));

    /* the computer teams */
    resetGame();
    srand(1);
    int most = computerLimit(1, buttler);
    check(u, "a computer limit is at least the base price", most >= basePrice[buttler]);
    check(u, "a computer limit is never more than the team's money", most <= money[1]);
    giveTo(1, buttler, 10000);
    check(u, "a team that has a wicketkeeper does not want another one", computerLimit(1, rizwan) == 0);

    /* the ranking: team 1 and team 2 both get 2 roles, team 2 spends less */
    resetGame();
    int order[TEAMS];
    giveTo(1, buttler, 10000);
    giveTo(1, kohli, 15000);
    giveTo(2, rizwan, 2000);
    giveTo(2, findPlayer("Travis Head"), 3000);
    rankTeams(order);
    check(u, "same points: the team with more money left is first", order[0] == 2);
    check(u, "the team with no players is last", order[2] == USER);

    /* reading the moves */
    char text[] = "W,3.5/p";
    readMoves(text);
    check(u, "'W,3.5/p' has 2 rounds", roundCount == 2);
    check(u, "round 1 has 2 moves, the second is 3.5", moveCount[0] == 2 && strcmp(moves[0][1], "3.5") == 0);
    check(u, "a small p becomes P", strcmp(moves[1][0], "P") == 0);
}

/* INTEGRATION: two pieces together. Does the program inside the Docker image
   behave exactly like the program compiled here? */
void testIntegration(void)
{
    heading("INTEGRATION", "do two pieces work together? (program + Docker image, program + server.py)");
    char native[6000], container[6000], out[20000];
    char *name = "the Docker container prints the same auction as the program";

#ifdef _WIN32
    skip("integration", name, "rand() is different on Windows, the image uses Linux");
#else
    if (!dockerReady()) {
        skip("integration", name, "needs Docker and: docker build -t auction:1.0 .");
    } else {
        game("7 " ALLPASS, native, sizeof native);
        run("docker run --rm auction:1.0 7 " ALLPASS, container, sizeof container);
        check("integration", name, strcmp(native, container) == 0);
    }
#endif

    name = "server.py passes the moves to auction.c and returns its winner";
    if (!websiteReady()) {
        skip("integration", name, "needs the website: python server.py");
    } else {
        website("/game?seed=7&moves=" ALLPASS, out, sizeof out);
        check("integration", name, strstr(out, "\"winner\": ") != NULL && strstr(out, "\"finished\": true") != NULL);
    }
}

/* SYSTEM: the whole application (page -> server.py -> Docker -> auction.c),
   checked against the requirements written before building it:
     R1: a full auction ends with a result for all 3 teams and a winner
     R2: a wrong bid is refused with a clear message
     R3: every team starts with 35 million euros */
void testSystem(void)
{
    heading("SYSTEM", "does the whole application meet the written requirements?");
    char out[20000];
    if (!websiteReady()) {
        skip("system", "R1, R2 and R3", "needs the website: python server.py");
        return;
    }
    website("/game?seed=7&moves=" ALLPASS, out, sizeof out);
    check("system", "R1: a full auction gives a result for 3 teams and a winner",
          strstr(out, "\"position\": 3") != NULL && strstr(out, "\"winner\": ") != NULL);
    website("/game?seed=7&moves=0.5", out, sizeof out);
    check("system", "R2: a bid below the base price is refused with a clear message",
          strstr(out, "\"ok\": false") != NULL && strstr(out, "at least") != NULL);
    website("/game?seed=7", out, sizeof out);
    check("system", "R3: every team starts with 35 million euros", strstr(out, "\"money\": 35.0") != NULL);
}

/* END TO END: a person plays the whole game in a real browser.
   A C program cannot click, so this is done by hand. */
void testEndToEnd(void)
{
    heading("END TO END", "can a person do the whole task, from the first click to the winner?");
    skip("end-to-end", "watch the intro, bid, pause, resume and see the winner",
         "manual: python server.py, then open http://localhost:8000");
}


/* ACCEPTANCE: user stories. The player decides if it is good enough.
     Story A: "As a player, I can start the game in the terminal and see the first player."
     Story B: "As a player, when I type a wrong bid, I am told what is wrong." */
void testAcceptance(void)
{
    heading("ACCEPTANCE", "does it give the player what they need?");
    char out[8000];

    writeKeys("keys.txt", "1\nexit\n");                    /* start, then leave */
    run(PROGRAM " < keys.txt", out, sizeof out);
    check("acceptance", "story A: typing 1 starts the auction and shows Jos Buttler first",
          strstr(out, "WELCOME TO AUCTION 2026") != NULL && strstr(out, "Jos Buttler") != NULL);
    check("acceptance", "story A: typing exit shows the result so far",
          strstr(out, "result so far") != NULL);

    writeKeys("keys.txt", "1\n1\n0.5\nexit\n");            /* start, start bidding, bid too low */
    run(PROGRAM " < keys.txt", out, sizeof out);
    check("acceptance", "story B: a bid of 0.5 million is refused and the player is told the lowest bid",
          strstr(out, "at least 2.00 million") != NULL);
    remove("keys.txt");
}

/* UI: what the person sees and types, in the terminal and on the web page */
void testUi(void)
{
    heading("UI", "is what the person sees and types clear?");
    char out[8000];

    writeKeys("keys.txt", "1\n1\nexit\n");
    run(PROGRAM " < keys.txt", out, sizeof out);
    remove("keys.txt");
    check("ui", "the terminal asks 'Type 1 to start' and then 'Your move'",
          strstr(out, "Type 1 to start the auction") != NULL && strstr(out, "Your move") != NULL);

    char *name = "the web page has the Bid button, Pause, Resume and Exit game";
    int found = fileHas("index.html", "id=\"bid1\"");
    if (found < 0) {
        skip("ui", name, "index.html is not in this folder");
    } else {
        check("ui", name, found && fileHas("index.html", "id=\"pauseBtn\"") &&
              fileHas("index.html", "id=\"resumeBtn\"") && fileHas("index.html", "Exit game"));
    }
}

/* API: the contract between server.py and the web page. If it changes, the page breaks. */
void testApi(void)
{
    heading("API", "does server.py keep its contract with the web page?");
    char out[20000];
    if (!websiteReady()) {
        skip("api", "the JSON contract", "needs the website: python server.py");
        return;
    }
    website("/game?seed=7", out, sizeof out);
    check("api", "/game answers with JSON (Content-Type: application/json)", strstr(out, "application/json") != NULL);
    check("api", "/game says ok and what SDO Warriors has to answer (waiting)",
          strstr(out, "\"ok\": true") != NULL && strstr(out, "\"waiting\": {") != NULL);
    website("/players", out, sizeof out);
    check("api", "/players lists the players with their base price", strstr(out, "\"base_price\"") != NULL);
    website("/nothing-here", out, sizeof out);
    check("api", "an unknown address answers 404", strstr(out, "404") != NULL);
}

/* VALIDATION: are the input rules enforced? Which inputs are accepted, which are refused? */
void testValidation(void)
{
    heading("VALIDATION", "which inputs are accepted and which are refused?");
    char out[3000], name[150];

    char *arguments[] = {"7", "7 2", "abc", "7 P extra", "7 0.5", "7 2.25", "7 36", "7 -5"};
    int codes[]       = {0,   0,     1,     1,           2,       2,        2,      2};
    for (int i = 0; i < 8; i++) {
        if (codes[i] == 0)
            snprintf(name, sizeof name, "'%s' is accepted", arguments[i]);
        else
            snprintf(name, sizeof name, "'%s' is refused with exit code %d", arguments[i], codes[i]);
        check("validation", name, game(arguments[i], out, sizeof out) == codes[i]);
    }
}


/* =====================================================================
   NON-FUNCTIONAL: how well
   ===================================================================== */

/* SECURITY:  A command hidden in a move must be refused, not run. */
void testSecurity(void)
{
    heading("SECURITY", "can it be abused?");
    char out[3000];

    remove("hacked.txt");
    int code = game("7 \"2;echo hi>hacked.txt\"", out, sizeof out);
    FILE *file = fopen("hacked.txt", "r");
    check("security", "a command hidden in a move is refused and never runs", code != 0 && file == NULL);
    if (file != NULL) {
        fclose(file);
        remove("hacked.txt");
    }

    char *name = "the Docker image does not run as root (USER 65534)";
    int found = fileHas("Dockerfile", "USER 65534");
    if (found < 0)
        skip("security", name, "Dockerfile is not in this folder");
    else
        check("security", name, found);
}

/* PERFORMANCE: is it fast enough? 20 full auctions */
void testPerformance(void)
{
    heading("PERFORMANCE", "is it fast enough?");
    char out[6000];
    time_t start = time(NULL);
    for (int i = 0; i < 20; i++)
        game("7 " ALLPASS, out, sizeof out);
    int seconds = (int)(time(NULL) - start);
    printf("      20 full auctions took about %d seconds\n", seconds);
    check("performance", "20 full auctions take less than 5 seconds", seconds < 5);
}

/* STRESS: far more input than normal. It must be refused cleanly. */
void testStress(void)
{
    heading("STRESS", "what happens with far too much input?");
    char moves[400] = "7 ";
    char out[3000];
    for (int i = 0; i < 80; i++)
        strcat(moves, "W,");                          /* 80 moves in one round, the limit is 60 */
    check("stress", "80 moves in one round are refused with exit code 1, no crash",
          game(moves, out, sizeof out) == 1);
}


int main(void)
{
    char buildOutput[2000];

    /* build the program we test: auction.c -> auction_test */
    int buildCode = run("gcc -Wall -Wextra -o auction_test auction.c", buildOutput, sizeof buildOutput);

    title("TIMING: smoke -> sanity -> regression");
    testSmoke(buildCode, buildOutput);
    if (buildCode != 0) {
        printf("\nauction.c does not compile, so the other tests were not run:\n%s", buildOutput);
        failed++;
    } else {
        testSanity();
        testRegression();

        title("SIZE: unit -> integration -> system -> end to end");
        testUnit();
        testIntegration();
        testSystem();
        testEndToEnd();

        title("VIEWPOINT: acceptance, UI, API, validation");
        testAcceptance();
        testUi();
        testApi();
        testValidation();

        title("NON-FUNCTIONAL: security, performance, stress");
        testSecurity();
        testPerformance();
        testStress();
    }

    remove(PROGRAM);         /* clean up the program we built for the tests */

    printf("\n%d passed, %d failed, %d skipped\n", passed, failed, skipped);
    if (failed == 0)
        printf("All tests passed\n");
    else
        printf("Some tests failed\n");

    return failed > 0;      /* 0 = everything passed; GitHub Actions turns red on anything else */
}
