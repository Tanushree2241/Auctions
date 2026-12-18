# Dockerfile - packs the AUCTION 2026 program into a small image
#
# Build:  docker build -t auction:1.0 .
# Run:    docker run -it --rm auction:1.0           play in the terminal
#         docker run --rm auction:1.0 7 "W,3.5,P"   what the website uses


#  stage 1: run the tests and compile 
FROM gcc:14.2 AS build

WORKDIR /app
COPY auction.c test_auction.c players.csv ./

# the tests inside Docker: if one test fails, ./test_auction ends with 1
# and the whole docker build stops, so a broken program never becomes an image.
# Tests that need Docker or the website cannot run in here, so they are skipped.
RUN gcc -Wall -Wextra -o test_auction test_auction.c && ./test_auction

# -static puts everything the program needs into one file,
# so it can run in the empty image below
RUN gcc -Wall -Wextra -static -o auction auction.c

#  stage 2: the final image 
FROM scratch

ARG VERSION=1.0
LABEL version="${VERSION}"
LABEL description="AUCTION 2026 - cricket player auction game"

# the program looks for players.csv in the folder it runs in, which is / here
WORKDIR /
COPY --from=build /app/auction /auction
COPY players.csv /players.csv

# never run as root
USER 65534:65534

# docker run auction:1.0 <arguments> starts /auction with those arguments
ENTRYPOINT ["/auction"]
