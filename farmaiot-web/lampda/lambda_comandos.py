import json
import boto3

iot_client = boto3.client('iot-data', region_name='sa-east-1')

def lambda_handler(event, context):
    headers = {
        'Access-Control-Allow-Origin': '*',
        'Access-Control-Allow-Headers': 'authorization, content-type',
        'Access-Control-Allow-Methods': 'POST, OPTIONS'
    }

    try:
        body = json.loads(event.get('body', '{}'))
        comando = body.get('comando')
        valor   = body.get('valor')

        if comando != 'setpoint':
            return {
                'statusCode': 400,
                'headers': headers,
                'body': json.dumps({'erro': 'Comando desconhecido'})
            }

        if valor is None or float(valor) < 15 or float(valor) > 60:
            return {
                'statusCode': 400,
                'headers': headers,
                'body': json.dumps({'erro': 'Valor fora do range (15-60)'})
            }

        payload = json.dumps({
            'comando': 'setpoint',
            'valor': float(valor)
        })

        iot_client.publish(
            topic='farmaiot/comandos',
            qos=1,
            payload=payload
        )

        return {
            'statusCode': 200,
            'headers': headers,
            'body': json.dumps({'resultado': 'ok', 'valor': float(valor)})
        }

    except Exception as e:
        return {
            'statusCode': 500,
            'headers': headers,
            'body': json.dumps({'erro': str(e)})
        }
