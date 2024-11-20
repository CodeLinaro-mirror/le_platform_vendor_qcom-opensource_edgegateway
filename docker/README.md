# Sample Docker Container for Sample Values parser

This project build sample value parser docker images targets for **Arm64**.

## Table of Contents

* [Prerequisites](#Prerequisites)
  * [Ubuntu Version](#Ubuntu_Version)
  * [Add internal docker registry mirror. (optional)](#Add_internal_docker_registry_mirror)
  * [Docker Must Be Configured On The Host System (one time)](#Docker_Host_System)
* [Docker Images](#Docker_Images)
  * [Sample Value Parser](#Sample_Value_Parser)
* [Examples For Development](#Examples_For_Development)
  * [SV Parser Applications](#SVParser_Applications)

<div id="Prerequisites">

## Prerequisites

<div id="Ubuntu_Version">

### Ubuntu Version

Ubuntu 18.04 or Ubuntu 20.04 or Ubuntu 22.04 is required

<div id="Add_internal_docker_registry_mirror">

### Add internal docker registry mirror. (optional)

1. Add corresponding *docker-registry-mirror-url* value in the tag "registry-mirrors" in: /etc/docker/daemon.json

```json
{
        "registry-mirrors": [<docker-registry-mirror-url>]
}
```

2. Restart the docker service to take the new settings.

```bash
sudo systemctl restart docker
```

<div id="Docker_Host_System(one_time)">

### Docker Must Be Configured On The Host System (one time)

#### Cleanup Old Versions

```bash
sudo apt remove docker-desktop
rm -r $HOME/.docker/desktop
sudo rm /usr/local/bin/com.docker.cli
sudo apt purge docker-desktop
```

#### Setup Docker Remote Repository

```bash
sudo apt-get update
sudo apt-get install \
    ca-certificates \
    curl \
    gnupg \
    lsb-release
sudo mkdir -p /etc/apt/keyrings
curl -fsSL https://download.docker.com/linux/ubuntu/gpg | sudo gpg --dearmor -o /etc/apt/keyrings/docker.gpg
    echo \
      "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/docker.gpg] https://download.docker.com/linux/ubuntu \
      $(lsb_release -cs) stable" | sudo tee /etc/apt/sources.list.d/docker.list > /dev/null
```

#### Install Docker Engine

```bash
sudo apt-get update
sudo apt-get install docker-ce docker-ce-cli
```

#### Add User to Docker Group

```bash
sudo groupadd docker
sudo usermod -aG docker $USER
newgrp docker
```

***Please note that until PC reboot, *newgrp docker* should be invoked on every new console open***

#### To Test If Docker Setup Was Successful

```bash
docker run hello-world
```

#### How to change Docker image installation directory?

If trying to run build image script results in ```No space left on device```, this can be fixed by moving docker directory to ```/local/mnt```

***Here are the necessary steps:***

```bash
# Stop docker
service docker stop
# Verify no docker process is running
ps faux
# Check docker directory structure
sudo ls /var/lib/docker/
# Backup current docker dir
tar -zcC /var/lib docker > /mnt/pd0/var_lib_docker-backup-$(date +%s).tar.gz
# Move the docker dir to a new partition
mv /var/lib/docker /local/mnt/docker
# Make a symlink to the docker dir in the new partition
ln -s /local/mnt/docker /var/lib/docker
# Make sure docker directory structure has remained unchanged
sudo ls /var/lib/docker/
# Start docker
service docker start
```

***Restart all containers after moving docker directory***

<div id="Docker_Images">

## Docker Images

<div id="Sample_Value_Parser">
svparser to fetch data from Virtual function over DPDK, decode and process data generated from GenSv. 

<div id="Continuous_Development_After_Initial_Setup">

### Continuous Development After Initial Setup

#### Building Docker Image

```
LOCAL MACHINE # DOCKER_BUILDKIT=1 docker build --load -t svparser .
```
#### Save Compiled Docker Image

```
LOCAL MACHINE # docker save svparser -o svparser_image.tar
```

#### Load Saved Docker Image Locally Connected Device

```
LOCAL MACHINE # adb push svparser_image.tar /tmp
HOST          # scp /tmp/svparser_image.tar root@<Critical VM IP>:/tmp
```

#### Load Device Container

```
HOST # ssh root@<Critical VM IP>
docker load -i svparser_image.tar
```
If trying to load image results in ```No space left on device```, this can be fixed by updating docker configs.

Create new file `daemon.json`
```
{
    "data-root":"/tmp/docker"
}
```
```
VM  # systemctl stop docker
HOST# scp daemon.json root@<Critical VM IP>:/etc/docker/
VM  #systemctl start docker
```


<div id="SVParser_Applications">

### Sample Value parser Applications

```
VM # docker run --rm -d \
-v /usr/lib/libpaho-mqtt3a.so.1:/usr/lib/libpaho-mqtt3a.so.1 \
-v /usr/lib/libpaho-mqttpp3.so.1:/usr/lib/libpaho-mqttpp3.so.1 \
-v /usr/lib/libsqlite3.so.0:/usr/lib/libsqlite3.so.0 \
-v /usr/lib/librte_ethdev.so.21:/usr/lib/librte_ethdev.so.21 \
-v /usr/lib/librte_mbuf.so.21:/usr/lib/librte_mbuf.so.21 \
-v /usr/lib/librte_mempool.so.21:/usr/lib/librte_mempool.so.21 \
-v /usr/lib/librte_eal.so.21:/usr/lib/librte_eal.so.21 \
-v /usr/lib/libpaho-mqtt3as.so.1:/usr/lib/libpaho-mqtt3as.so.1 \
-v /usr/lib/libnuma.so.1:/usr/lib/libnuma.so.1 \
-v /usr/lib/librte_kvargs.so.21:/usr/lib/librte_kvargs.so.21 \
-v /usr/lib/librte_telemetry.so.21:/usr/lib/librte_telemetry.so.21 \
-v /usr/lib/librte_net.so.21:/usr/lib/librte_net.so.21 \
-v /usr/lib/librte_eal.so.21.0:/usr/lib/librte_eal.so.21.0 \
-v /usr/lib/librte_hash.so.21:/usr/lib/librte_hash.so.21 \
-v /usr/lib/librte_pci.so.21:/usr/lib/librte_pci.so.21 \
-v /usr/lib/librte_ring.so.21:/usr/lib/librte_ring.so.21 \
-v /usr/lib/librte_rcu.so.21:/usr/lib/librte_rcu.so.21 \
-v /usr/lib/librte_cryptodev.so.21:/usr/lib/librte_cryptodev.so.21 \
-v /usr/lib/librte_eventdev.so.21:/usr/lib/librte_eventdev.so.21 \
-v /usr/lib/librte_security.so.21:/usr/lib/librte_security.so.21 \
-v /usr/lib/librte_timer.so.21:/usr/lib/librte_timer.so.21 \
-v /usr/lib/librte_bbdev.so.21:/usr/lib/librte_bbdev.so.21 \
-v /usr/lib/librte_regexdev.so.21:/usr/lib/librte_regexdev.so.21 \
-v /usr/lib/librte_rawdev.so.21:/usr/lib/librte_rawdev.so.21 \
-v /usr/lib/librte_pipeline.so.21:/usr/lib/librte_pipeline.so.21 \
-v /usr/lib/librte_port.so.21:/usr/lib/librte_port.so.21 \
-v /usr/lib/librte_sched.so.21:/usr/lib/librte_sched.so.21 \
-v /usr/lib/librte_table.so.21:/usr/lib/librte_table.so.21 \
-v /usr/lib/librte_meter.so.21:/usr/lib/librte_meter.so.21 \
-v /usr/lib/librte_ip_frag.so.21:/usr/lib/librte_ip_frag.so.21 \
-v /usr/lib/librte_kni.so.21:/usr/lib/librte_kni.so.21 \
-v /usr/lib/librte_lpm.so.21:/usr/lib/librte_lpm.so.21 \
-v /usr/lib/librte_acl.so.21:/usr/lib/librte_acl.so.21 \
-v /usr/lib/librte_compressdev.so.21:/usr/lib/librte_compressdev.so.21 \
-v /usr/lib/librte_vhost.so.21:/usr/lib/librte_vhost.so.21 \
-v /usr/lib/librte_stack.so.21:/usr/lib/librte_stack.so.21 \
-v /usr/lib/librte_gso.so.21:/usr/lib/librte_gso.so.21 \
-v /usr/lib/dpdk/pmds-21.0:/usr/lib/dpdk/pmds-21.0:ro \
-v /dev/hugepages:/dev/hugepages \
--device=/dev/vfio/vfio \
--cap-add SYS_NICE \
--cap-add SYS_RAWIO \
--cap-add=IPC_LOCK \
--network host \
--device=/dev/vfio/<VF_ID> \
--cpuset-cpus=<CPU_CORE> \
--name parser_vf_<VF_ID> \
svparser 
```

### Check container logs

```
docker logs parser_vf_<VF_ID>
```
