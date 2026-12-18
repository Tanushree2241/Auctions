# AUCTION 2026 - Cricket Player Auction 🏏

AUCTION 2026 is a cricket player auction game that I built for the Software Development and Operation course. You are the team SDO Warriors and you bid against two computer teams, Australia Thunder and England Royals, to buy international cricket players. The game logic is written in C, and the same program runs in the terminal, inside a Docker container, as Kubernetes Jobs, in GitHub Actions and behind a website.

Written By: Tanushree Jain (tjain@constructor.university)
Course: Software Development and Operation, Constructor University, Fall 2026


## The idea

In the course we wrote small C programs that take parameters from the user and calculate a result, like the exponential calculator: you give a base and an exponent, the program calculates the power, and if the input is wrong it prints an error and ends with an exit code. I wanted to keep this same structure of input, calculation and output, but make the calculation more interesting than one formula.

In real cricket leagues like the IPL, teams do not sign players directly. They buy them at a live auction. Every team has a fixed amount of money, a player comes up, the teams raise their paddles, the price goes up, and when nobody bids anymore the player is sold to the last bidder. My game is a smaller version of this.

In my program:

- the input is a seed number and the moves of SDO Warriors (bids, waits and passes)
- the calculation is the value of every player, how much each computer team is willing to pay, the bids of the computer teams, who buys which player, and the points and ranking at the end
- the output is every bid and sale, and the final table with the winner
- wrong input, like a bid that is too low, is refused with a clear error message and an exit code, the same way as in the exponential example


## How the game works

- There are 3 teams and each team starts with 35 million euros.
- There are 11 players from 9 countries: 2 wicketkeepers, 3 batters, 3 all-rounders and 3 bowlers.
- Every team has 4 places, one for each role: wicketkeeper (WK), batter (BAT), all-rounder (AR) and bowler (BOWL). A team can only buy one player per role.
- A player comes up with a base price, which is the lowest price allowed.
- You can bid any amount above the current bid in steps of 0.1 million, as long as you have the money.
- Every new bid starts a 5 second countdown again. When the countdown runs out, the last bidder buys the player.
- Players that nobody buys come back one more time at the end.
- At the end, every team gets 2 points for every role it has filled, so 8 points is the maximum. The team with the most points wins. If two teams have the same points, the team with more money left wins.

The two computer teams have their own bidding style. Australia Thunder is aggressive: it is willing to pay up to 15 percent more than a player is worth, makes bigger jumps and likes bowlers. England Royals is careful: it pays around the normal value, raises in small steps and likes batters. This style is fixed in the code and does not change between games.

The batting, bowling and fielding ratings in players.csv are made up for the game. They are not real statistics of the players.

On the website there is also a short animated intro that explains the auction, with a small animated pitch for each role: the batter hits the ball, the bowler bowls, the wicketkeeper catches and the all-rounder does both. During the game you can pause with the Pause button or the Esc key. While the game is paused, the countdown and the computer teams stop, and from the pause menu you can resume or exit. If you exit, you see the result so far but no winner, because the auction was not finished.


## How all the parts work together

```mermaid
flowchart LR
    A["Player"] --> B["index.html in the browser"]
    B <-->|"HTTP and JSON on port 8000"| C["server.py"]
    C -->|"docker run auction:1.0 seed moves"| D["auction.c in a Docker container"]
    D -->|"reads"| E["players.csv"]
    D -->|"result lines"| C
```

The project follows a client-server architecture. The browser is the client. It sends a request to server.py, and server.py answers. The request and response use HTTP on port 8000 of localhost, and the answer comes back as JSON.

It is also a layered (N-tier) architecture, because every part has one job and only talks to the part next to it:

- presentation layer: index.html, what the player sees and clicks
- application layer: server.py, which takes the requests from the browser and passes them on
- logic layer: auction.c, where all the rules and calculations are
- data layer: players.csv, the list of players

The same split also fits the model-view-controller pattern. auction.c is the model, because it holds the rules and decides what happens. index.html is the view. server.py is the controller, because it takes the moves of the player, runs the model and gives the result back to the view.

The way the data moves through the program is like a pipe and filter. The browser turns the clicks into a moves text, auction.c turns the moves into result lines, and server.py turns the lines into JSON for the browser. Each step only changes the data and passes it on.

An important decision was that the server does not keep the game in memory. Every time the player does something, the browser sends the seed and all the moves of the game so far, and auction.c plays the whole auction again from the beginning. Because of the seed, the computer teams make exactly the same decisions every time, so the replay always gives the same result. This way the rules are only in one place, the C program, and the browser never decides anything by itself.

I built the project step by step, in an iterative and incremental way like in the DevOps model from the lectures. I started with a small working version, the C program in the terminal, and in every iteration I added one more working part: the Docker image, the Kubernetes Jobs, the GitHub Actions pipelines, the website and then the redesign of the website. After every step I tested again before moving on.


## The C program: auction.c

auction.c is the main part of the project. It reads the players, runs every round of the auction, decides the bids of the computer teams, checks the bids of SDO Warriors and calculates the final result. I only used basic C: arrays, loops, functions, string.h, fopen and fgets to read the file, and srand and rand for the random parts.

Compile it with:

```
gcc -Wall -Wextra -o auction auction.c
```

### Two ways to run it

If you start the program without arguments, you play the game in the terminal:

```
./auction
```

It shows a welcome text with the rules, then every player with his details, and you type a bid like 3.5, press Enter to wait for the other teams, type s to skip a player or type exit to leave. Here the seed comes from the clock with srand(time(NULL)), so every game is different.

If you give a seed and moves, the program replays the game and prints the result as simple lines. This is the mode that the website, Docker, Kubernetes and the tests use:

```
./auction 7 "W,3.5,W,P/P"
```

### Why there is a seed

The computer teams use rand(). After srand(seed), rand() always gives the same numbers in the same order. So the same seed and the same moves always give the same auction. I need this for three reasons:

- the website runs the program again after every move, so the computer teams have to make the same choices every time
- the tests and the Kubernetes Jobs can check for an exact winner, for example seed 7 is always won by England Royals
- if there is a bug, I can repeat it with the same seed

The website picks a new random seed for every game, so the player still gets a different auction each time.

The seed does not change the nature of a team. Australia is always aggressive and England is always careful. The seed only changes the random parts: the mood of a team for each player, the size of the jumps, if a team gets nervous near its limit, if a team gets carried away when you are leading, and how fast each team reacts.

rand() works differently on Windows and Linux, so the same seed can give a different auction on Windows. This is one more reason why I run the program in Docker, because the container is always Linux and gives the same result on every computer.

### The moves

The moves are what SDO Warriors did, written as text. Rounds are separated by a slash and the moves inside a round by a comma. A number is a bid in million euros with at most one decimal, W means I waited and let the computer team that was thinking make its bid, and P means I am out of this round.

For example, W,3.5,W,P/P means: in round 1 wait, bid 3.5 million, wait and then pass, and in round 2 pass.

When the program reaches the end of the moves and needs my next decision, it stops and prints a WAITING line. The website reads this line and shows the bidding buttons.

### The output lines

```
TEAMNAME 2 England Royals         team number and name
ROUND 1 1 2.00                    round, player, base price
BID 2 2.00 986                    team, amount, thinking time in milliseconds
BID 0 3.50 0                      a bid of SDO Warriors (team 0)
WAITING 1 1 4.00 2 1 5.50 760     round, player, price, leader, next team, its bid, delay
SOLD 1 1 15.50                    player, team, price
UNSOLD 5                          player 5 was not bought
ACCELERATED 1                     number of unsold players that come back
TEAM 1 2.50 2 1 3                 team, money left, number of players, player ids
BOUGHT 2 4 2.00                   team, player, price
RESULT 1 2 4 8 9.50 25.50         position, team, players, points, spent, left
WINNER 2 England Royals
```

### Exit codes

Like the programs from class, my program tells the system if it worked with an exit code. Results are printed to stdout and error messages to stderr, so a script can tell them apart.

| Exit code | Meaning |
|---|---|
| 0 | everything is fine |
| 1 | wrong arguments, for example a seed with letters or too many moves |
| 2 | the bid is not allowed: too low, more money than the team has, already the highest bidder, or the role is already filled |
| 3 | players.csv is missing or a line in it is broken |

The exit codes are important for the rest of the project, because Docker, Kubernetes and GitHub Actions all decide if something passed or failed by looking at the exit code.

### How a computer team decides what to bid

1. Every player gets one rating, based on his role. For a batter, batting counts 80 percent and fielding 20 percent. For a bowler, bowling counts 80 percent. For a wicketkeeper, batting counts 60 percent and fielding (keeping) 40 percent. For an all-rounder, his better skill counts most.
2. The value of a player is his base price plus 0.45 million for every rating point above 60. For example, Virat Kohli has a rating of 92.8, so his value is 16.76 million.
3. When a player comes up, every computer team decides its limit once: the value times the team style times a small bonus for its favourite role times a random mood between 0.85 and 1.15. The limit is never more than the money the team has, and it is 0 if the team already has a player for this role.
4. A team bids as long as the next bid is under its limit. Near the limit it can get nervous and stop, and when SDO Warriors is leading it can sometimes go a bit over its limit.
5. If more than one team wants to bid, each one gets a random reaction time and the fastest one bids first. On the website, this reaction time is how long the team is shown as "thinking".

All money is stored in thousands of euros as whole numbers, so 35 million is stored as 35000. This way there are no rounding problems with decimal numbers.

### Data structures and the algorithm

I used arrays for everything: one array for every player field (name, country, role, ratings, base price, who bought him and for how much), arrays for the money and squad size of each team, a three dimensional array of characters for the moves, and a queue array for the order in which the players come up. The unsold players are added to the end of the queue, which is how they get their second chance.

The algorithm always ends, because there are 11 players and every player comes back at most once. One game grows linearly with the number of players. The ranking at the end compares every pair of teams, which is fine for 3 teams. 20 full games take less than a second.


## The player data: players.csv

players.csv has one line per player with the columns id, name, country, role, batting style, bowling style, batting, bowling, fielding and base price. auction.c reads it with fopen and fgets and splits every line at the commas. If the file is missing or a line does not have all 10 parts, the program stops with exit code 3. Keeping the players in a separate file means I can change the players without changing the code.


## Testing the C code: test_auction.c

test_auction.c has 73 checks. I grouped them the same way as the testing lectures, by when the test runs, how much of the program it tests, whose need it checks, and how well the program works. Every line is printed as PASS, FAIL or SKIP with the type of test in brackets, for example PASS [unit] Kohli's value is 16.76 million.

When to run a test:

- Smoke tests run first and check if the program works at all: auction.c compiles with no warnings and starts with exit code 0. If these fail, there is no point in running the rest.
- Sanity tests check the last thing I changed. My last changes were that SDO Warriors can bid any amount in steps of 0.1 million, and that a team can only buy one player per role, so these are tested here.
- Regression tests check that what worked before still works after every change: known inputs still give the same output, the same seed and moves give exactly the same auction, and seed 7 is still won by England Royals.

How much of the program is tested at once:

- Unit tests (36 of them) call one function directly and compare the answer to an answer I worked out by hand, like reading the players, reading a bid, the rating and value of a player, the points of a team, which bids are allowed, the limits of the computer teams, the ranking and reading the moves.
- Integration tests check two parts together: the program inside the Docker container must print exactly the same as the program compiled on my computer, and server.py must pass the moves to auction.c and return its winner.
- System tests check the whole application, from the website through server.py and Docker to auction.c, against requirements I wrote before building it: a full auction gives a result for all 3 teams and a winner, a wrong bid is refused with a clear message, and every team starts with 35 million euros.
- The end to end test is playing a whole game in the browser, from the intro to the winner. A C program cannot click, so this one I do by hand and the test file shows it as skipped with the instructions.

Whose need is checked:

- Acceptance tests are written as user stories from the point of view of the player: "as a player I can start the game in the terminal and see the first player", and "as a player, when I type a wrong bid, I am told what is wrong".
- UI tests check what the player sees: the terminal asks to type 1 to start and then asks for the move, and the web page has the Bid, Pause, Resume and Exit game buttons.
- API tests check the contract between server.py and the web page: /game answers with JSON, /players lists the players, and an unknown address answers 404.
- Validation tests go through a table of inputs and check that each one is accepted or refused with the right exit code.

How well it works:

- The security test hides a command inside a move, and checks that it is refused and never runs. It also checks that the Docker image does not run as root.
- The performance test plays 20 full auctions and they must take less than 5 seconds.
- The stress test sends 80 moves in one round, more than the limit of 60, and the program must refuse it with exit code 1 and not crash.

Some tests need Docker or the running website. When those are not there, the tests are skipped instead of failed, so the file also works inside the Docker build and on a computer without Docker. It works on Windows, Mac and Linux.

```
gcc -Wall -Wextra -o test_auction test_auction.c
./test_auction
```


## Docker: Dockerfile, .dockerignore and test.sh

The Dockerfile is the recipe for the image, the image is the package with my program, and a container is a running copy of the image. The container makes sure the program runs the same way on every computer, which solves the "it works on my machine" problem.

My Dockerfile has two stages, which is called a multi-stage build:

- The first stage starts from the gcc image, which has the compiler and a full Linux system. It copies auction.c, test_auction.c and players.csv, runs the tests and compiles the program. If a test fails, the build stops, so a broken program can never become an image. I copy the source files before compiling so that Docker can reuse the layers from the cache when nothing changed.
- The second stage starts from scratch, a completely empty image, and only gets the compiled program and players.csv from the first stage. Everything else, like the compiler, is thrown away. Because scratch has no system libraries at all, the program is compiled with -static so that everything it needs is inside the one file.

Because of this, the final image is only about 1.25 MB instead of more than 1 GB, it is fast to download and start, and there is nothing inside it, like a shell, that an attacker could use. The container also runs as user 65534 (nobody) and not as root.

.dockerignore lists the files that Docker does not need for the build, like the .git folder, compiled programs and test results, so they are not sent to Docker.

test.sh has 22 tests that run against the finished image, without looking inside the code. They run real containers and check what they print and which exit code they end with. They cover smoke tests (the image starts, the terminal game starts), functional tests (the program waits for SDO Warriors, a bid is shown), system tests (a whole game until the winner), regression tests (the same seed gives the same result), security tests (a command hidden in a move is refused, the container is not root), a performance test and a stress test.

```
docker build -t auction:1.0 .
docker run --rm -it auction:1.0
docker run --rm auction:1.0 7 "P/P/P/P/P/P/P/P/P/P/P/P/P/P/P"
sh test.sh auction:1.0
```

For the terminal game -it is needed, because -i connects the keyboard and -t gives a terminal.


## Kubernetes: Job.yaml, Job-bad.yaml, Job-parallel.yaml and CronJob.yaml

Kubernetes runs containers on a cluster. When I run kubectl apply, the YAML file goes to the API server, which saves it in etcd. The controller sees that a Job needs a pod, the scheduler picks a node for it, and the kubelet on that node starts the container.

I used Jobs and not a Deployment, because my program calculates a result and then ends, like the exponential example. A Job runs a pod until it finishes. A Deployment would keep restarting the program forever, which only makes sense for something that should always be running, like a web server.

All four files use restartPolicy Never and backoffLimit 0, so a failed pod is not started again and the failure is visible. They use imagePullPolicy IfNotPresent, because the image is built locally and not downloaded. Every pod runs as a non-root user and has resource requests (16Mi of memory and 50m CPU reserved) and limits (at most 64Mi of memory and 250m CPU, which is a quarter of one core).

- Job.yaml runs one pod that plays a full auction with seed 7. It must complete and the last line must be WINNER 2 England Royals.
- Job-bad.yaml runs a game where SDO Warriors bids 0.5 million, below the base price of 2 million. The program ends with exit code 2 and Kubernetes marks the Job as Failed. This shows that Kubernetes notices an error inside the container.
- Job-parallel.yaml runs 3 pods at the same time with completions 3 and parallelism 3. All three use the same seed, so all three must print the same winner. This shows that the program works the same way in multiple pods.
- CronJob.yaml creates a new Job every 10 minutes (the schedule `*/10 * * * *` in cron format) that plays an "auction of the day". It keeps the last 3 successful and the last failed Job, so old Jobs do not pile up.

On my computer I use the Kubernetes that is built into Docker Desktop, with plain kubectl and without minikube. The image I build with docker build can be used by this cluster straight away.

```
kubectl apply -f Job.yaml
kubectl wait --for=condition=complete job/auction-job --timeout=60s
kubectl logs job/auction-job

kubectl apply -f Job-bad.yaml
kubectl get jobs

kubectl apply -f Job-parallel.yaml
kubectl get pods -l job-name=auction-parallel-job
kubectl logs -l job-name=auction-parallel-job --tail=1

kubectl apply -f CronJob.yaml
kubectl create job auction-cron-test --from=cronjob/auction-cron
kubectl logs job/auction-cron-test

kubectl delete -f Job.yaml -f Job-bad.yaml -f Job-parallel.yaml -f CronJob.yaml
kubectl delete job auction-cron-test
```

A Job cannot be changed after it is created, so to run it again with different arguments it has to be deleted first and then applied again.


## GitHub Actions: ci.yml and ci-website.yml

GitHub Actions runs my pipelines automatically on every push to main, on pull requests, and when I press Run workflow. They also run on a branch called broken, so I can test a change that might fail without touching main. Every job runs on a fresh Ubuntu machine, called a runner.

ci.yml is continuous integration and continuous delivery in five jobs. Each job only starts when the job before it passed, using needs, so nothing is built or published if an earlier step failed.

1. lint checks the Dockerfile with hadolint without running it.
2. unit-tests compiles auction.c, plays one real game and checks the exact winner, and runs test_auction.c. A green build alone does not prove that the program works, so the pipeline checks a real result.
3. build-and-test builds the Docker image (the tests also run inside the build), runs test.sh against it and runs test_auction.c again, this time with the image, so the integration test runs too. The image is saved as a file and uploaded as an artifact, because every job runs on its own machine and the next job needs the image.
4. kubernetes-test installs k3s, a small official Kubernetes, directly on the runner, loads the image into it and runs all four YAML files. It checks that Job.yaml completes with the right winner, that Job-bad.yaml fails, that Job-parallel.yaml has 3 pods with 3 identical winners, and that the CronJob works when started by hand. It waits for the cluster to be ready with retries instead of a fixed wait time, and if something fails it prints the details of the Jobs and pods to help find the problem.
5. publish only runs on main. It pushes the tested image to GitHub Packages as ghcr.io/tanushree2241/auction with three tags: 1.0, latest and the commit id, so every image can be traced back to its code. This is the continuous delivery part: after every good push, a tested image is ready for anyone to download.

ci-website.yml tests the website. It builds the image, starts server.py in the background, waits until /health answers, and then runs test-web.sh and test_auction.c. With the website running, the system, API and integration tests in test_auction.c are not skipped anymore. If something fails, it prints the server log.

Both pipelines upload their test results as artifacts, so they can be downloaded from the Actions page.


## The website: server.py, index.html and test-web.sh

server.py is a small web server written with the Python standard library. It has four addresses:

- / sends the web page index.html
- /players sends the players from players.csv as JSON
- /game?seed=7&moves=... runs the C program with docker run, reads the result lines and sends them back as JSON
- /health answers ok, so a pipeline or a load balancer can check that the server is up

server.py runs the program with a list of arguments and never as one shell command, so nobody can sneak in a command through the moves. Unknown addresses answer with 404. By default the server only listens on localhost.

index.html is the auction hall in the browser, in one file with HTML, CSS and JavaScript. It has the animated intro, a live bidding panel with the countdown and the bid history, a player card with an animated mini pitch for the role of the player, the profile of the player with his ratings, the three team desks with paddles, money and their squad, the pause menu and the result screen. The blurred stadium picture in the background is stored inside the file, so no extra image file is needed. The page never decides anything itself. Every bid of the computer teams comes from auction.c through server.py.

test-web.sh has 16 tests for the running website: smoke tests (the home page and /health load), API tests (/players returns the 11 players with their base price, unknown addresses answer 404), integration tests (a game through the website gives the same result as the C program), functional tests, security tests, a performance test (a full game answers in less than 3 seconds) and a load test (20 games one after the other).

```
docker build -t auction:1.0 .
python server.py
```

Then open http://localhost:8000 in the browser. In a second terminal, while the server is running:

```
sh test-web.sh
./test_auction
```

Without Docker, the server can also use the program compiled in the folder:

```
AUCTION_MODE=local python3 server.py
```

On Windows PowerShell:

```
$env:AUCTION_MODE="local"; python server.py
```

![The pause menu](screenshots/pause.jpg)

![The result at the end of the auction](screenshots/result.jpg)

I also tested the website by hand, because some things need a person: the intro scenes with Back and Skip, bidding with a typed amount and with the quick buttons, pausing and resuming (the countdown continues from where it stopped), exiting during an auction, starting a new auction, the result screen, and laptop screen sizes of 1366 x 768 and 1440 x 900.


## Git files: .gitignore and .gitattributes

I used Git for version control and made small commits after every working step. .gitignore stops files from being committed that can be made again from the code at any time, like the compiled programs (auction.exe, test_auction.exe), test results and editor settings.

.gitattributes makes Git always save the scripts and code files with Linux line endings. I work on Windows, which ends every line with two hidden characters, but Docker, GitHub Actions and Kubernetes run on Linux, which uses only one. Without this file, a script like test.sh could break on GitHub with errors about a hidden \r character.


## Results of my checks

- test_auction.c: all checks pass when Docker and the website are running
- test.sh: 22 of 22 tests pass
- test-web.sh: 16 of 16 tests pass
- both GitHub Actions pipelines pass
- auction.c compiles with gcc -Wall -Wextra -pedantic -std=c99 with no warnings
- AddressSanitizer and UndefinedBehaviorSanitizer found no memory errors
- in 300 automatic games, for every team the money spent plus the money left was always 35 million, and no team ever had two players for the same role
- when I pass on every player for 200 different seeds, England Royals wins 142 times and Australia Thunder 57 times. The careful team wins more often, because with the same points the team with more money left wins.


## Real auctions and my game

In the real IPL auction there is no limit per role. Teams build a squad of 18 to 25 players with at most 8 players from other countries, and the only real limit is their money. To keep the game short and the result easy to compare, my version has one player per role and 4 places per team, with points for filling the roles.
