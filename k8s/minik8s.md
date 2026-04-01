# 1. Apuntar Docker al daemon de minikube
eval $(minikube docker-env)

# 2. Verificar que ahora ves las imágenes de minikube
docker images | grep eop

# 3. Buildear desde la raíz del repo
docker build -f docker/server/Dockerfile -t eop-server:latest .

# 4. Forzar que el deployment use la imagen recién buildeada
kubectl rollout restart deployment/eop-server

# 5. Ver el estado
kubectl get pod -l app=eop-server -w
