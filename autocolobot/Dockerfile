FROM ubuntu:20.04
#FROM ubuntu:21.04
RUN apt-get update


# Install `tzdata` separately to avoid interactive input (see https://serverfault.com/questions/949991/how-to-install-tzdata-on-a-ubuntu-docker-image)
RUN DEBIAN_FRONTEND=noninteractive TZ=Etc/UTC apt-get -y install tzdata


# Install build essentials.
RUN apt-get install -o Acquire::ForceIPv4=true -y \
    automake \
    build-essential \
    cmake \
    git \
    golang \
    python3 \
    python3-pip \
    sudo \
    vim
#  python3-tk

RUN pip3 install matplotlib

# Install Colobot dependencies.
RUN apt-get install -o Acquire::ForceIPv4=true -y \
   freeglut3-dev \
   gettext \
   libboost-all-dev \
   libegl1-mesa-dev \
   libgles2-mesa-dev \
   libglew-dev \
   libglu1-mesa-dev \
   libjpeg-dev \
   libpng-dev \
   libopenal-dev \
   libphysfs-dev \
   libsdl2-2.0-0 \
   libsdl2-dev \
   libsdl2-image-2.0-0 \
   libsdl2-image-dev \
   libsdl2-ttf-dev \
   libsndfile-dev \
   libtiff5-dev \
   libwebp-dev \
   mesa-common-dev \
   python2

# Install tools.
RUN apt-get install -o Acquire::ForceIPv4=true -y \
  # To capture the screen.
  ffmpeg \
  # Virtual Frame Buffer.
  xvfb

# Install Node/NPM.
RUN apt-get install -o Acquire::ForceIPv4=true -y \
    npm \
    nodejs


# Create logs dir.
ENV LOGS_ROOT=/logs
RUN mkdir ${LOGS_ROOT}
RUN chmod a+rwx ${LOGS_ROOT}


# Install gotty.
ENV GOPATH=/go
RUN go get github.com/tools/godep
RUN go get github.com/yudai/gotty
WORKDIR /go/src/github.com/tools/godep
RUN go install
WORKDIR /go/src/github.com/yudai/gotty
RUN /go/bin/godep restore
RUN go install
RUN chmod -R a+rwx /go/bin


# Copy my version of ssb-browser-demo and build it.
COPY ssb-browser-demo /go/src/poun.ch/ssb-browser-demo
WORKDIR /go/src/poun.ch/ssb-browser-demo
RUN npm install
RUN npm run build


# Colobot installation directory.
ENV AUTOCOLOBOT_ROOT=/go/src/autocolobot
ENV COLOBOT_INSTALL=${AUTOCOLOBOT_ROOT}/build
# Autocolobot mode (the volcano save, the autonomous battle); without it the engine plays the stock game.
ENV COLOBOT_AUTOCOLOBOT=1


# Copy and build colobot.
RUN mkdir -p ${COLOBOT_INSTALL}
COPY colobot ${AUTOCOLOBOT_ROOT}/colobot
WORKDIR ${AUTOCOLOBOT_ROOT}/colobot
RUN cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=${COLOBOT_INSTALL}
RUN make | tee ${LOGS_ROOT}/make.log
RUN make install


# Copy autocolobot scripts, install dependencies.
COPY src ${AUTOCOLOBOT_ROOT}/src
RUN chmod -R a+rwx ${AUTOCOLOBOT_ROOT}/src
COPY savegame ${AUTOCOLOBOT_ROOT}/savegame
RUN chmod -R a+rwx ${AUTOCOLOBOT_ROOT}/savegame
COPY savegame ${COLOBOT_INSTALL}/share/games/colobot/savegame
RUN chmod -R a+rwx ${COLOBOT_INSTALL}/share/games/colobot
RUN mkdir ${LOGS_ROOT}/runlogs
RUN chmod a+rwx ${LOGS_ROOT}/runlogs

RUN chmod a+w /go
RUN chmod a+rxw /go/src
RUN chmod a+rxw /go/src/autocolobot
RUN chmod a+rxw /go/src/autocolobot/build
RUN chmod a+rxw /go/src/autocolobot/build/share
RUN chmod a+rxw /go/src/autocolobot/build/share/games
RUN chmod a+rxw /go/src/autocolobot/build/share/games/colobot
RUN chmod a+rxw /go/src/autocolobot/build/share/games/colobot/savegame

# Expose requierd ports. This is not required, it's more of a documentation.
EXPOSE 8080
EXPOSE 8081
EXPOSE 8082

RUN adduser developer #--home ${HOME} --gid 42 --uid 42 --shell /bin/bash
RUN usermod -aG sudo,audio,video developer

#RUN export uid=42 gid=42 && \
#    mkdir -p /home/developer && \
#    echo "developer:x:${uid}:${gid}:Developer,,,:/home/developer:/bin/bash" >> /etc/passwd && \
#    echo "developer:x:${uid}:" >> /etc/group && \
#    echo "developer ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/developer && \
#    chmod 0440 /etc/sudoers.d/developer && \
#    chown ${uid}:${gid} -R /home/developer
USER developer
ENV USER=developer
ENV HOME=/home/developer

COPY ./bootstrap.sh ${AUTOCOLOBOT_ROOT}/bootstrap.sh
#RUN chmod a+x ${AUTOCOLOBOT_ROOT}/bootstrap.sh

WORKDIR ${AUTOCOLOBOT_ROOT}/src
#CMD ["/bin/bash", "-c", "/go/src/autocolobot/bootstrap.sh"]
CMD ["/go/src/autocolobot/bootstrap.sh"]
