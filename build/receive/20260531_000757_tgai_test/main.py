import telebot
from google import genai

API_TG = ""
API_AI = ""

bot = telebot.TeleBot( API_TG  )
ai  = genai.Client( api_key=API_AI )

@bot.message_handler( content_types=['text'] )
def command_handler( message ):
    response = ai.models.generate_content(
        model = "gemini-2.5-flash",
        contents = message.text
    )

    bot.send_message( message.chat.id, response.text )
  


if __name__ == "__main__":
    print("Бот начал работу")
    bot.infinity_polling()

