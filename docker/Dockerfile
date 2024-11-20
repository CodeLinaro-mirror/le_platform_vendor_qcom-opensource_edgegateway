#Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
#SPDX-License-Identifier: BSD-3-Clause-Clear

#	Create sample docker container image for edgegateway.
#	This container used inside Critical VM to process data for
#	each Virtual function over SRIOV.
#	Prerequsit: prepare linux yocto base build and build the parser.

#	bitbake parser
#	copy tmp-glibc\deploy\ipk\armv8-2a\parser_0.1-r0_armv8-2a.ipk to this directory
#	cd to this directory
#	ar -xv parser_0.1-r0_armv8-2a.ipk
#	tar -xvf data.tar.xz (./usr/bin/parser-shared)

FROM --platform=linux/arm64 ubuntu:22.04

RUN apt-get clean

RUN ln -snf /usr/share/zoneinfo/$CONTAINER_TIMEZONE /etc/localtime && echo $CONTAINER_TIMEZONE > /etc/timezone

RUN apt-get update && apt-get -y install iproute2 iputils-ping

COPY ./usr/bin/parser-shared /usr/bin/
RUN chmod +x /usr/bin/parser-shared

WORKDIR /usr/bin/
ENTRYPOINT [ "./parser-shared" ]

#DOCKER_BUILDKIT=1 docker build --load -t svparser .
#docker save svparser -o svparser_image.tar
